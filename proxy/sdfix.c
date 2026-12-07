/* Sea Dogs fix (sdfix) 1.0: a ddraw.dll proxy for Sea Dogs (Akella, 2000; GOG 1.06).
 *
 * Loads the DirectDraw it chains to (sdfix.ini [chain] ddraw=..., shipped as dgVoodoo 2, default
 * Windows' own) and passes every export on, then fixes the game for modern widescreen displays:
 *   - Hor+ field of view for the 3D world; letterboxed cutscenes kept at their 4:3 framing
 *   - the 2D screens (menus, travel map, ...) laid out at 4:3 and scaled up, centred, with the mouse
 *     mapped to them (the travel map no longer breaks at non-4:3 sizes)
 *   - the main menu's 3D pointer sized for the 4:3 screens
 *   - the logo movies shown (MCI draws them with GDI, which a full-screen D3D display hides)
 *   - the game's fonts loaded from sdfix\fonts\ for this process only
 *   - DPI awareness, which the game otherwise needs a compatibility setting for
 *   - the spyglass's zoom no longer cuts away your own ship and the water near it
 *   - voice cues started as the scene changes heard in full, not swallowed by the fade-in
 *   - fast travel's letterbox wipe at sea kept widescreen (not taken for a cutscene)
 *   - fast travel's blank fades to black (under dgVoodoo it froze on a dim view of the sea)
 * Failures are logged to sdfix.log beside the game ([debug] log=1 logs every distinct call shape).
 *
 * Copyright (c) 2026 cyberpunkgothic.  MIT licence: see LICENSE.txt.
 */
#define CINTERFACE
#define COBJMACROS
#define INITGUID
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <stddef.h>
#include <intrin.h>
#define PSAPI_VERSION 2
#include <psapi.h>
#include <ddraw.h>
#include <d3d.h>
#include <mmsystem.h>
#include <vfw.h>
#include <dsound.h>
#include <malloc.h>
#include <math.h>
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "vfw32.lib")

/* ---- log ------------------------------------------------------------------------------------- */
static FILE *logf_;
static char dir_[MAX_PATH];
static unsigned frame_, scenes_;
/* the 2D screens at a 4:3 size of their own (see "2D screens" below) */
static int ui_vw_, ui_vh_;              /* the size they're told (0: off) */
static int ui_active_;                  /* one of them has asked */
static unsigned draws3d_;               /* 3D draws in this frame (none: a 2D frame) */
static long scr_w_, scr_h_;             /* the display mode */
static void *dd4_;                      /* the DirectDraw object that makes the surfaces */
static int frame_ui_, frame_world_;    /* this frame: the 2D modules drew / any other game module drew */
static void ui_upscale(void *primary);
static void *prim_;                     /* the flipping primary surface */
static int mv_on_, mv_in_;              /* a logo movie is playing / we're flipping one */
static int mv_paint(void *primary);
static void mv_tick(void);
static RECT cine_band_;
static void cine_bars(void *primary);
static int ui_mode_;                    /* a 2D screen is up (mouse mapped to the 4:3 picture) */
static int frame_any_;                  /* draws of any kind this frame */
static int trace_;                      /* sdfix.ini [debug] trace=1: one line per frame */
static HRESULT up_hr_;                  /* the last 2D-screen scaling result */
static int dump_on_;                    /* F11 pressed: this frame's draws are all logged */
static void ui_map(long *x, long *y);
static void ui_mode_set(int on);
static void *draw_from(const char *what, void **sp);
static void vbox(void *m, DWORD fvf, void *v, DWORD n);
typedef struct { BYTE *lo, *hi; char name[32]; int ui; } MR;    /* a game module's code */
static MR *mod_of(void *a);
static void mods_refresh(void);
static CRITICAL_SECTION cs_;
static int fade_fix_, hold_on_;           /* (fast travel's blank: see hold_frame) */
static void *hold_surf_;                /* the game's surface holding the grab */
static int hold_used_;                  /* (the game copied the grab to the screen this frame) */
static int wipe_meas_;                  /* (a fast-travel wipe is on: measure each frame's brightness) */
#define WIPE_N 1024
static DWORD wipe_st_[WIPE_N];          /* (when, and how bright, each frame of the wipe) */
static float wipe_sl_[WIPE_N];
static int wipe_n_;
static DWORD wipe_t_;
static double wipe_lum_;
static void hold_start(void *surf);
static DWORD hold_t_;
static DWORD grab_t_;                  /* (debug: when the screen was last grabbed) */
#define GRAB_ON (grab_t_ && GetTickCount() - grab_t_ < 6000)

static void L(const char *fmt, ...)
{
    va_list a;
    if (!logf_) return;
    EnterCriticalSection(&cs_);
    fprintf(logf_, "%8lu f%-6u ", GetTickCount(), frame_);
    va_start(a, fmt);
    vfprintf(logf_, fmt, a);
    va_end(a);
    fputc('\n', logf_);
    fflush(logf_);
    LeaveCriticalSection(&cs_);
}

/* once per distinct key (FNV-1a of the formatted line), failures up to 5 times per key */
#define SEEN_N 8192
static unsigned seen_h[SEEN_N];
static unsigned char seen_c[SEEN_N];
static int once(const char *s, int fail)
{
    static unsigned used;
    unsigned h = 2166136261u, i;
    for (; *s; s++) h = (h ^ (unsigned char)*s) * 16777619u;
    if (!h) h = 1;
    for (i = h % SEEN_N;; i = (i + 1) % SEEN_N) {
        if (seen_h[i] == h) {
            if (seen_c[i] < 255) seen_c[i]++;
            return fail && seen_c[i] <= 5;
        }
        if (!seen_h[i]) {
            if (used >= SEEN_N * 3 / 4) return 0;   /* (full: no new lines; the probe always ends,
                                                         as a quarter of the slots stay empty) */
            if (++used == SEEN_N * 3 / 4) L("(log: distinct-line table full, no new lines from here)");
            seen_h[i] = h;
            seen_c[i] = 1;
            return 1;
        }
    }
}
static int verbose_;
static int dpi_ok_;                    /* sdfix.ini [debug] log=1: every distinct call shape, not just failures */
static void LO(int fail, const char *fmt, ...)    /* log once per distinct text */
{
    char b[512];
    va_list a;
    if (!fail && !verbose_) return;
    va_start(a, fmt);
    _vsnprintf(b, sizeof b - 1, fmt, a);
    b[sizeof b - 1] = 0;
    va_end(a);
    if (once(b, fail)) L("%s", b);
}

static const char *guid_s(REFIID g)
{
    static char b[4][48];
    static int n;
    char *s = b[n++ & 3];
    struct { const IID *id; const char *name; } k[] = {
        { &IID_IDirectDraw, "IDirectDraw" }, { &IID_IDirectDraw2, "IDirectDraw2" },
        { &IID_IDirectDraw4, "IDirectDraw4" }, { &IID_IDirectDraw7, "IDirectDraw7" },
        { &IID_IDirectDrawSurface, "Surface" }, { &IID_IDirectDrawSurface2, "Surface2" },
        { &IID_IDirectDrawSurface3, "Surface3" }, { &IID_IDirectDrawSurface4, "Surface4" },
        { &IID_IDirectDrawSurface7, "Surface7" }, { &IID_IDirect3D, "IDirect3D" },
        { &IID_IDirect3D2, "IDirect3D2" }, { &IID_IDirect3D3, "IDirect3D3" },
        { &IID_IDirect3DTexture, "Texture" }, { &IID_IDirect3DTexture2, "Texture2" },
        { &IID_IDirect3DHALDevice, "HALDevice" }, { &IID_IDirect3DRGBDevice, "RGBDevice" },
        { &IID_IDirectDrawClipper, "Clipper" }, { &IID_IDirectDrawPalette, "Palette" },
        { &IID_IDirectDrawGammaControl, "Gamma" }, { &CLSID_DirectDraw, "CLSID_DirectDraw" },
        { &CLSID_DirectDraw7, "CLSID_DirectDraw7" }, { &CLSID_DirectDrawClipper, "CLSID_DDClipper" },
    };
    int i;
    for (i = 0; i < (int)(sizeof k / sizeof k[0]); i++)
        if (IsEqualGUID(g, k[i].id)) return k[i].name;
    sprintf(s, "{%08lx-%04x-%04x-%02x%02x}", g->Data1, g->Data2, g->Data3, g->Data4[0], g->Data4[1]);
    return s;
}

/* ---- vtable patching -------------------------------------------------------------------------- */
enum { K_DD = 1, K_SURF, K_D3D, K_DEV, K_VP, K_CF };
typedef struct { void **vtbl; int kind, ver; void *orig[64]; } VT;
static VT vts_[64];
static int nvt_;

static VT *vt_of(void *obj)
{
    void **v = *(void ***)obj;
    int i;
    for (i = 0; i < nvt_; i++)
        if (vts_[i].vtbl == v) return &vts_[i];
    return NULL;
}
static VT *vt_add(void *obj, int kind, int ver)
{
    VT *t = vt_of(obj);
    if (t) return t;
    if (nvt_ >= 64) return NULL;
    t = &vts_[nvt_++];
    t->vtbl = *(void ***)obj;
    t->kind = kind;
    t->ver = ver;
    L("hook vtable %p kind %d ver %d", t->vtbl, kind, ver);
    return t;
}
static void patch(VT *t, int idx, void *fn)
{
    DWORD old;
    if (!t || t->orig[idx] || t->vtbl[idx] == fn) return;
    VirtualProtect(&t->vtbl[idx], sizeof(void *), PAGE_EXECUTE_READWRITE, &old);
    t->orig[idx] = t->vtbl[idx];
    t->vtbl[idx] = fn;
    VirtualProtect(&t->vtbl[idx], sizeof(void *), old, &old);
}
#define IDX(vt, m) ((int)(offsetof(vt, m) / sizeof(void *)))
#define ORIG(obj, idx) (vt_of(obj)->orig[idx])

static void hook_obj(void *obj, REFIID iid);

/* ---- surfaces ---------------------------------------------------------------------------------- */
static void surf_s(void *s, char *b)    /* "WxH caps" */
{
    DDSURFACEDESC2 d;
    IDirectDrawSurface4 *p = (IDirectDrawSurface4 *)s;
    if (!s) { strcpy(b, "-"); return; }
    memset(&d, 0, sizeof d);
    d.dwSize = sizeof(DDSURFACEDESC2);
    if (FAILED(p->lpVtbl->GetSurfaceDesc(p, &d))) {
        memset(&d, 0, sizeof d);
        d.dwSize = sizeof(DDSURFACEDESC);
        if (FAILED(p->lpVtbl->GetSurfaceDesc(p, &d))) { sprintf(b, "%p?", s); return; }
    }
    sprintf(b, "%lux%lu/%lu c%08lx", d.dwWidth, d.dwHeight, d.ddpfPixelFormat.dwRGBBitCount,
            d.ddsCaps.dwCaps);
}
static DWORD caps_of(const char *surf)  /* (the caps in a surf_s string) */
{
    const char *c = strstr(surf, " c");
    return c ? strtoul(c + 2, NULL, 16) : 0;
}
static void rect_s(const RECT *r, char *b)
{
    if (r) sprintf(b, "(%ld,%ld-%ld,%ld)", r->left, r->top, r->right, r->bottom);
    else strcpy(b, "(all)");
}

typedef HRESULT (WINAPI *QI_t)(void *, REFIID, void **);
static HRESULT WINAPI any_QI(void *This, REFIID iid, void **out)
{
    HRESULT hr = ((QI_t)ORIG(This, 0))(This, iid, out);
    VT *t = vt_of(This);
    LO(FAILED(hr), "QI kind %d v%d -> %s = %08lx", t ? t->kind : 0, t ? t->ver : 0, guid_s(iid), hr);
    if (SUCCEEDED(hr) && out && *out) hook_obj(*out, iid);
    return hr;
}

static int surf_wh(void *s, long *w, long *h)
{
    DDSURFACEDESC2 d;
    IDirectDrawSurface4 *p = (IDirectDrawSurface4 *)s;
    memset(&d, 0, sizeof d);
    d.dwSize = sizeof(DDSURFACEDESC2);
    if (FAILED(p->lpVtbl->GetSurfaceDesc(p, &d))) {
        memset(&d, 0, sizeof d);
        d.dwSize = sizeof(DDSURFACEDESC);
        if (FAILED(p->lpVtbl->GetSurfaceDesc(p, &d))) return 0;
    }
    *w = (long)d.dwWidth;
    *h = (long)d.dwHeight;
    return 1;
}

/* Trim a blit's rectangles to the two surfaces, moving the other rectangle in step (keeping the
   stretch).  The game asks for rectangles outside its surfaces when the screen is bigger than it
   expected: the travel map's source starts off the map picture's edge at 2560x1440 (the whole map
   was refused, DDERR_INVALIDRECT); labels ask for more than their surface holds.  -> 0: nothing left */
static int clip_pair(RECT *s, long sw, long sh, RECT *d, long dw, long dh)
{
    double kx = (double)(d->right - d->left) / (s->right - s->left);
    double ky = (double)(d->bottom - d->top) / (s->bottom - s->top);
    long v;
    if (s->right <= s->left || s->bottom <= s->top || d->right <= d->left || d->bottom <= d->top) return 0;
    if (s->left < 0) { d->left += (long)(-s->left * kx + 0.5); s->left = 0; }
    if (s->top < 0) { d->top += (long)(-s->top * ky + 0.5); s->top = 0; }
    if (s->right > sw) { d->right -= (long)((s->right - sw) * kx + 0.5); s->right = sw; }
    if (s->bottom > sh) { d->bottom -= (long)((s->bottom - sh) * ky + 0.5); s->bottom = sh; }
    if (d->left < 0) { v = (long)(-d->left / kx + 0.5); s->left += v; d->left = 0; }
    if (d->top < 0) { v = (long)(-d->top / ky + 0.5); s->top += v; d->top = 0; }
    if (d->right > dw) { v = (long)((d->right - dw) / kx + 0.5); s->right -= v; d->right = dw; }
    if (d->bottom > dh) { v = (long)((d->bottom - dh) / ky + 0.5); s->bottom -= v; d->bottom = dh; }
    return s->right > s->left && s->bottom > s->top && d->right > d->left && d->bottom > d->top;
}

typedef HRESULT (WINAPI *Blt_t)(void *, RECT *, void *, RECT *, DWORD, DDBLTFX *);
static HRESULT WINAPI s_Blt(void *This, RECT *dr, void *src, RECT *sr, DWORD fl, DDBLTFX *fx)
{
    Blt_t f = (Blt_t)ORIG(This, IDX(IDirectDrawSurface4Vtbl, Blt));
    HRESULT hr = f(This, dr, src, sr, fl, fx);
    draw_from("Blt", (void **)_AddressOfReturnAddress());
    char a[64], b[64], c[48], d[48];
    surf_s(This, a); surf_s(src, b); rect_s(dr, c); rect_s(sr, d);
    if (hr == DDERR_INVALIDRECT && src) {
        long sw, sh, dw, dh;
        RECT s2, d2;
        if (surf_wh(src, &sw, &sh) && surf_wh(This, &dw, &dh)) {
            if (sr) s2 = *sr; else SetRect(&s2, 0, 0, sw, sh);
            if (dr) d2 = *dr; else SetRect(&d2, 0, 0, dw, dh);
            if (!clip_pair(&s2, sw, sh, &d2, dw, dh))
                hr = DD_OK;                                         /* nothing of it on either */
            else
                hr = f(This, &d2, src, &s2, fl, fx);
            LO(FAILED(hr), "Blt dst %s %s <- src %s %s fl %08lx: trimmed to (%ld,%ld-%ld,%ld) <- "
               "(%ld,%ld-%ld,%ld) = %08lx", a, c, b, d, fl, d2.left, d2.top, d2.right, d2.bottom, s2.left,
               s2.top, s2.right, s2.bottom, hr);
            return hr;
        }
    }
    LO(FAILED(hr), "Blt dst %s %s <- src %s %s fl %08lx = %08lx", a, c, b, d, fl, hr);
    if (hold_on_ && src && src == hold_surf_) hold_used_ = 1;
    if (fade_fix_ && SUCCEEDED(hr) && src && !hold_on_ && caps_of(b) & DDSCAPS_PRIMARYSURFACE &&
        !(caps_of(a) & (DDSCAPS_PRIMARYSURFACE | DDSCAPS_BACKBUFFER | DDSCAPS_FRONTBUFFER)))
        hold_start(This);                                             /* (fast travel grabbing the screen) */
    if (verbose_ && src && strstr(b, "c1000e238") && !GRAB_ON) {     /* (from the primary: a grab) */
        L("grab: the screen was grabbed (a fade?): watching 6 s");
        grab_t_ = GetTickCount();
    }
    else if (GRAB_ON && !(strstr(a, "c1000601c") && (!src || strstr(b, "c00000840")))) {
        MR *m = (MR *)draw_from("Blt", (void **)_AddressOfReturnAddress());
        L("grab:   Blt dst %s %s <- src %s %s fl %08lx by %s", a, c, b, d, fl, m ? m->name : "?");
    }
    if (dump_on_) L("  dump: Blt dst %s %s <- src %s %s fl %08lx", a, c, b, d, fl);
    return hr;
}
typedef HRESULT (WINAPI *BltFast_t)(void *, DWORD, DWORD, void *, RECT *, DWORD);
static HRESULT WINAPI s_BltFast(void *This, DWORD x, DWORD y, void *src, RECT *sr, DWORD fl)
{
    HRESULT hr = ((BltFast_t)ORIG(This, IDX(IDirectDrawSurface4Vtbl, BltFast)))(This, x, y, src, sr, fl);
    draw_from("BltFast", (void **)_AddressOfReturnAddress());
    char a[64], b[64], d[48];
    surf_s(This, a); surf_s(src, b); rect_s(sr, d);
    LO(FAILED(hr), "BltFast dst %s at %lu,%lu <- src %s %s fl %08lx = %08lx", a, x, y, b, d, fl, hr);
    if (dump_on_) L("  dump: BltFast dst %s at %lu,%lu <- src %s %s", a, x, y, b, d);
    return hr;
}
/* ---- sound (DirectSound) -------------------------------------------------------------------------
   On a scene change the game fades every sound in from silence over about two seconds (SetVolume -10000,
   then a ramp back).  The voice cue for arriving (gototown: "Hide your daughters, the captain's in
   port!", and the like) is started just before that fade, so it is caught in it and its first second
   and a half can't be heard.  [sound] cues=1: a one-shot sound started at an audible volume moments
   before it is muted keeps the volume it was started at until the game's ramp reaches it again.
   [debug] sound=1 logs it. */
static int snd_dbg_, snd_fix_;
static DWORD flip_t_;                   /* (time of the last flip) */
typedef struct { void *b; DWORD size, play_t; LONG vol, play_vol; int held; } SB;
#define NSB 2048
static SB sbs_[NSB];                    /* the game's sound buffers */
static int nsb_, sb_next_;
static SB *sb_of(void *b)
{
    int i;
    for (i = 0; i < nsb_; i++) if (sbs_[i].b == b) return &sbs_[i];
    return NULL;
}
static DWORD sb_size(void *b) { SB *s = sb_of(b); return s ? s->size : 0; }
static void **dsb_vt_, *dsb_orig_[21], **ds_vt_, *ds_orig_[11];
typedef HRESULT (WINAPI *DSB3_t)(void *, DWORD, DWORD, DWORD);
typedef HRESULT (WINAPI *DSB1_t)(void *, DWORD);
typedef HRESULT (WINAPI *DSB0_t)(void *);
typedef HRESULT (WINAPI *DSB2p_t)(void *, DWORD *, DWORD *);
static HRESULT WINAPI dsb_Play(void *This, DWORD r1, DWORD pri, DWORD fl)
{
    HRESULT hr = ((DSB3_t)dsb_orig_[12])(This, r1, pri, fl);
    SB *s = sb_of(This);
    if (s) {
        s->held = 0;
        s->play_t = (fl & DSBPLAY_LOOPING) ? 0 : GetTickCount();    /* (only one-shot sounds are cues) */
        s->play_vol = s->vol;
        if (snd_dbg_ && s->size > 20000)
            L("snd: Play %p (%lu bytes) fl %lu at volume %ld = %08lx", This, s->size, fl, s->vol, hr);
    }
    return hr;
}
static HRESULT WINAPI dsb_Stop(void *This)
{
    SB *s = sb_of(This);
    if (s) s->held = 0, s->play_t = 0;
    return ((DSB0_t)dsb_orig_[18])(This);
}
static HRESULT WINAPI dsb_SetVol(void *This, DWORD v)
{
    SB *s = sb_of(This);
    LONG want = (LONG)v;
    if (s) {
        DWORD now = GetTickCount();
        s->vol = want;
        if (snd_fix_ && s->play_t) {
            if (!s->held && want <= DSBVOLUME_MIN && s->play_vol > DSBVOLUME_MIN + 2000 &&
                now - s->play_t < 250) {
                s->held = 1;
                if (snd_dbg_) L("snd: cue %p (%lu bytes) muted %lu ms after it started: kept at %ld",
                                This, s->size, now - s->play_t, s->play_vol);
            }
            if (s->held) {
                if (want >= s->play_vol || now - s->play_t > 8000) {
                    s->held = 0;
                    if (snd_dbg_) L("snd: cue %p back to the game's volume %ld after %lu ms", This, want,
                                    now - s->play_t);
                }
                else v = (DWORD)s->play_vol;
            }
        }
    }
    return ((DSB1_t)dsb_orig_[15])(This, v);
}
static void dsb_hook(void *b, DWORD size)
{
    void **v = *(void ***)b;
    DWORD old;
    SB *s = sb_of(b);
    if (!s) {
        if (nsb_ < NSB) s = &sbs_[nsb_++];
        else s = &sbs_[sb_next_++ % NSB];       /* (full: reuse the oldest slots) */
    }
    memset(s, 0, sizeof *s);
    s->b = b;
    s->size = size;
    s->vol = 0;                                 /* (DirectSound's default: full volume) */
    if (dsb_vt_) return;
    dsb_vt_ = v;
    VirtualProtect(v, 21 * sizeof(void *), PAGE_EXECUTE_READWRITE, &old);
    memcpy(dsb_orig_, v, sizeof dsb_orig_);
    v[12] = dsb_Play; v[18] = dsb_Stop; v[15] = dsb_SetVol;
    VirtualProtect(v, 21 * sizeof(void *), old, &old);
}
typedef HRESULT (WINAPI *CSB_t)(void *, const DSBUFFERDESC *, void **, void *);
typedef HRESULT (WINAPI *DUP_t)(void *, void *, void **);
static HRESULT WINAPI ds_Create(void *This, const DSBUFFERDESC *d, void **out, void *u)
{
    HRESULT hr = ((CSB_t)ds_orig_[3])(This, d, out, u);
    if (SUCCEEDED(hr) && out && *out && !(d->dwFlags & DSBCAPS_PRIMARYBUFFER)) dsb_hook(*out, d->dwBufferBytes);
    if (snd_dbg_ && d->dwBufferBytes > 20000) L("snd: CreateSoundBuffer %lu bytes fl %08lx = %08lx %p", d->dwBufferBytes, d->dwFlags, hr, out ? *out : 0);
    return hr;
}
static HRESULT WINAPI ds_Dup(void *This, void *src, void **out)
{
    HRESULT hr = ((DUP_t)ds_orig_[5])(This, src, out);
    if (SUCCEEDED(hr) && out && *out) dsb_hook(*out, sb_size(src));
    if (snd_dbg_ && sb_size(src) > 20000) L("snd: Duplicate %p (%lu bytes) = %08lx %p", src, sb_size(src), hr, out ? *out : 0);
    return hr;
}
typedef HRESULT (WINAPI *DSC_t)(const GUID *, void **, void *);
static DSC_t real_dsc_;
static HRESULT WINAPI my_DirectSoundCreate(const GUID *g, void **out, void *u)
{
    HRESULT hr = real_dsc_(g, out, u);
    L("snd: DirectSoundCreate = %08lx", hr);
    if (SUCCEEDED(hr) && out && *out && !ds_vt_) {
        void **v = *(void ***)*out;
        DWORD old;
        ds_vt_ = v;
        VirtualProtect(v, 11 * sizeof(void *), PAGE_EXECUTE_READWRITE, &old);
        memcpy(ds_orig_, v, sizeof ds_orig_);
        v[3] = ds_Create; v[5] = ds_Dup;
        VirtualProtect(v, 11 * sizeof(void *), old, &old);
    }
    return hr;
}
static void snd_init(void)
{
    void **slot = (void **)0x0043100C;  /* ENGINE.exe's import of DSOUND ordinal 1 (DirectSoundCreate) */
    DWORD pr;
    HMODULE ds = GetModuleHandleA("dsound.dll");    /* (loaded already: the game imports it) */
    if (!ds || *slot != (void *)GetProcAddress(ds, "DirectSoundCreate")) { L("snd: DirectSoundCreate import not found"); return; }
    real_dsc_ = (DSC_t)*slot;
    VirtualProtect(slot, sizeof(void *), PAGE_READWRITE, &pr);
    *slot = my_DirectSoundCreate;
    VirtualProtect(slot, sizeof(void *), pr, &pr);
}
static void snd_frame(void)             /* (debug: long frames, e.g. loading) */
{
    DWORD now = GetTickCount();
    if (flip_t_ && now - flip_t_ > 150) L("snd: frame took %lu ms", now - flip_t_);
    flip_t_ = now;
}

/* ---- fast travel's blank: a fade to black -------------------------------------------------------
   Fast travel (SKIP_TIME.dll) grabs the screen into a surface of its own as its letterbox wipe ends, and
   copies that picture to the screen every frame while time passes; then the world fades back in.  Windows'
   own DirectDraw gave the grab back black, so the screen cut to black; under dgVoodoo the grab works and
   the screen froze on a dim view of the sea.  [view] fades=1: the grabbed picture is faded to black (at the game's own rate)
   in the game's own surface, and stays black until the world is drawn again.  (Not the back buffer:
   locking that under dgVoodoo left it busy, and the game froze.) */
typedef HRESULT (WINAPI *Lock_t0)(void *, RECT *, void *, DWORD, HANDLE);
typedef HRESULT (WINAPI *Unlock_t0)(void *, RECT *);
static WORD *hold_px_;                  /* (the grab as it was) */
static DWORD hold_w_, hold_h_;
static int hold_done_, hold_idle_;
static WORD fade_lut_[65536];
/* A surface method, whether we hooked it (the original) or not (straight from its vtable).  Unlock isn't
   hooked: ORIG alone gave NULL there, the call faulted, and the grab stayed locked (busy). */
static void *s_meth(void *obj, int idx)
{
    void *f = ORIG(obj, idx);
    return f ? f : (*(void ***)obj)[idx];
}
#define S_LOCK(s, d)  ((Lock_t0)s_meth(s, IDX(IDirectDrawSurface4Vtbl, Lock)))(s, NULL, d, DDLOCK_WAIT, NULL)
#define S_UNLOCK(s)   ((Unlock_t0)s_meth(s, IDX(IDirectDrawSurface4Vtbl, Unlock)))(s, NULL)
/* The average brightness (0-1) of a locked 16-bit picture's middle band (inside the wipe's letterbox),
   from every 8th pixel of every 8th line. */
static double band_lum(const DDSURFACEDESC2 *d)
{
    DWORD m[3] = { d->ddpfPixelFormat.dwRBitMask, d->ddpfPixelFormat.dwGBitMask, d->ddpfPixelFormat.dwBBitMask };
    long y, x, y0 = (long)d->dwHeight / 2 - (long)(d->dwHeight * 0.29), y1 = (long)d->dwHeight - y0;
    double sum = 0;
    unsigned long n = 0;
    int c;
    if (d->ddpfPixelFormat.dwRGBBitCount != 16 || !m[0] || !m[1] || !m[2]) return 0;
    for (y = y0; y < y1; y += 8) {
        const WORD *row = (const WORD *)((const BYTE *)d->lpSurface + y * d->lPitch);
        for (x = 0; x < (long)d->dwWidth; x += 8, n++)
            for (c = 0; c < 3; c++) sum += (double)(row[x] & m[c]) / m[c];
    }
    return n ? sum / (3.0 * n) : 0;
}
/* The game's fade-out runs with the wipe (about 1.5 s) but only gets part of the way to black; the fade
   from the grab carries on at the rate the game's was going at the end.  Each frame of the wipe is
   measured; the rate is the straight line through its last 250 ms, and the fade from the grab carries
   that rate on to black.  (Wipe start to grab as a straight line if that fails; 0.4 s if all fails.) */
static DWORD hold_ms_ = 400;
static float in_b_;                     /* (where the game's fade-in starts, 0-1; 0 = not known) */
static DWORD in_T_, in_t_;              /* (its length; when it began, 0 = not on) */
static void wipe_measure(void *primary)
{
    IDirectDrawSurface4 *p = (IDirectDrawSurface4 *)primary, *back = NULL;
    DDSCAPS2 caps;
    DDSURFACEDESC2 d;
    if (wipe_meas_ == 2 && (GetTickCount() - wipe_t_ > 2500 || wipe_n_ >= WIPE_N)) {   /* (the fade-in: log it) */
        int i, next = 0;
        for (i = 0; i < wipe_n_; i++)
            if ((long)wipe_st_[i] >= next) {
                L("fast travel: fade-in at %4lu ms: brightness %.3f", wipe_st_[i], wipe_sl_[i]);
                next = wipe_st_[i] + 100;
            }
        wipe_meas_ = 0;
        return;
    }
    if (GetTickCount() - wipe_t_ > 5000 || wipe_n_ >= WIPE_N) { wipe_meas_ = 0; return; }
    memset(&caps, 0, sizeof caps);
    caps.dwCaps = DDSCAPS_BACKBUFFER;
    if (FAILED(p->lpVtbl->GetAttachedSurface(p, &caps, &back)) || !back) { wipe_meas_ = 0; return; }
    memset(&d, 0, sizeof d);
    d.dwSize = sizeof d;
    if (SUCCEEDED(S_LOCK(back, &d))) {
        double l = band_lum(&d);
        S_UNLOCK(back);
        if (!wipe_n_) wipe_lum_ = l;
        wipe_st_[wipe_n_] = GetTickCount() - wipe_t_;
        wipe_sl_[wipe_n_++] = (float)l;
    }
    else wipe_meas_ = 0;
    back->lpVtbl->Release(back);
}
static void hold_length(double grab_lum)
{
    DWORD wipe = hold_t_ - wipe_t_, last;
    double b = wipe_lum_ > 0.01 ? grab_lum / wipe_lum_ : -1, rate = 0;   /* (rate: brightness lost a ms) */
    double st = 0, sl = 0, stt = 0, stl = 0, n = 0;
    int i, next = 0;
    wipe_meas_ = 0;
    hold_ms_ = 400;
    for (i = 0; i < wipe_n_; i++)       /* (the curve, every 100 ms, for the log) */
        if ((long)wipe_st_[i] >= next) {
            L("fast travel: wipe at %4lu ms: brightness %.3f", wipe_st_[i], wipe_sl_[i]);
            next = wipe_st_[i] + 100;
        }
    last = wipe_n_ ? wipe_st_[wipe_n_ - 1] : 0;
    for (i = 0; i < wipe_n_; i++)
        if (wipe_st_[i] + 250 >= last) {
            st += wipe_st_[i]; sl += wipe_sl_[i]; stt += (double)wipe_st_[i] * wipe_st_[i];
            stl += (double)wipe_st_[i] * wipe_sl_[i]; n++;
        }
    if (n >= 5 && n * stt - st * st > 0)
        rate = -(n * stl - st * sl) / (n * stt - st * st);
    if (rate > 0 && grab_lum > 0)
        hold_ms_ = (DWORD)(grab_lum / rate);
    else if (wipe_t_ && wipe >= 300 && wipe <= 5000 && b > 0.02 && b < 0.95)
        hold_ms_ = (DWORD)(wipe * b / (1 - b));
    if (hold_ms_ < 150) hold_ms_ = 150;
    if (hold_ms_ > 3000) hold_ms_ = 3000;
    /* (for the fade-in, which mirrors the fade-out: from b back up to full over the wipe's length) */
    in_b_ = 0;
    if (wipe >= 300 && wipe <= 5000 && b > 0.02 && b < 0.95) { in_b_ = (float)b; in_T_ = wipe; }
    L("fast travel: the wipe took %lu ms (%d frames measured) and left the picture at %.0f%% (%.3f of %.3f); "
      "at the end it was losing %.6f a ms: fading out over %lu ms", wipe, wipe_n_, b * 100, grab_lum,
      wipe_lum_, rate, hold_ms_);
}
static void hold_start(void *surf)
{
    DDSURFACEDESC2 d;
    DWORD y;
    HRESULT hr;
    memset(&d, 0, sizeof d);
    d.dwSize = sizeof d;
    if (FAILED(S_LOCK(surf, &d))) {
        LO(1, "fast travel fade: the grab can't be read");
        return;
    }
    if (d.ddpfPixelFormat.dwRGBBitCount == 16) {
        free(hold_px_);
        hold_px_ = (WORD *)malloc(d.dwWidth * d.dwHeight * 2);
        if (hold_px_) {
            for (y = 0; y < d.dwHeight; y++)
                memcpy(hold_px_ + y * d.dwWidth, (BYTE *)d.lpSurface + y * d.lPitch, d.dwWidth * 2);
            hold_w_ = d.dwWidth; hold_h_ = d.dwHeight;
            hold_surf_ = surf;
            hold_on_ = 1;
            hold_done_ = hold_idle_ = hold_used_ = 0;
            hold_t_ = GetTickCount();
            L("fast travel: screen grabbed (%lux%lu), fading it to black", hold_w_, hold_h_);
            hold_length(band_lum(&d));
        }
    }
    hr = S_UNLOCK(surf);
    LO(FAILED(hr), "fast travel fade: unlocking the grab = %08lx", hr);
}
static void hold_end(const char *why)
{
    hold_on_ = 0;
    hold_surf_ = NULL;
    free(hold_px_);
    hold_px_ = NULL;
    L("fast travel: %s", why);
    if (!strcmp(why, "the world is back") && in_b_ > 0) {
        in_t_ = GetTickCount();
        L("fast travel: fading in from black over %lu ms", (DWORD)(in_T_ / (1 - in_b_)));
    }
}
/* The game's fade-in starts where its fade-out stopped (about 55%), so after the black it jumped straight
   to that.  Each frame of it is darkened on top, so that together they rise from black in a straight line
   at the game's own rate (the fade-out's): the game's is b + (1-b)t/T, the aim (1-b)t/T, until full.  The
   letterbox still clears when the game's does; the picture finishes brightening a little after. */
static WORD in_lut_[65536];
static void fade_in_frame(void *primary)
{
    IDirectDrawSurface4 *p = (IDirectDrawSurface4 *)primary, *back = NULL;
    DDSCAPS2 caps;
    DDSURFACEDESC2 d;
    DWORD t = GetTickCount() - in_t_, x, y;
    double game = in_b_ + (1 - in_b_) * (t < in_T_ ? (double)t / in_T_ : 1.0);
    double aim = (1 - in_b_) * t / in_T_, m = aim / game;
    static int lut_m = -1;
    int mi;
    if (m >= 1 || t > 10000) { in_t_ = 0; L("fast travel: faded in"); return; }
    mi = (int)(m * 256);
    memset(&caps, 0, sizeof caps);
    caps.dwCaps = DDSCAPS_BACKBUFFER;
    if (FAILED(p->lpVtbl->GetAttachedSurface(p, &caps, &back)) || !back) { in_t_ = 0; return; }
    memset(&d, 0, sizeof d);
    d.dwSize = sizeof d;
    if (SUCCEEDED(S_LOCK(back, &d))) {
        if (d.ddpfPixelFormat.dwRGBBitCount == 16) {
            if (mi != lut_m) {
                DWORD mk[3] = { d.ddpfPixelFormat.dwRBitMask, d.ddpfPixelFormat.dwGBitMask,
                                d.ddpfPixelFormat.dwBBitMask };
                int sh[3] = { 0, 0, 0 }, c, i;
                for (c = 0; c < 3; c++) while (mk[c] && !((mk[c] >> sh[c]) & 1)) sh[c]++;
                for (i = 0; i < 65536; i++) {
                    DWORD o = 0;
                    for (c = 0; c < 3; c++)
                        o |= ((DWORD)((((i & mk[c]) >> sh[c]) * mi + 128) >> 8) << sh[c]) & mk[c];
                    in_lut_[i] = (WORD)o;
                }
                lut_m = mi;
            }
            for (y = 0; y < d.dwHeight; y++) {
                WORD *row = (WORD *)((BYTE *)d.lpSurface + y * d.lPitch);
                for (x = 0; x < d.dwWidth; x++) row[x] = in_lut_[row[x]];
            }
        }
        if (FAILED(S_UNLOCK(back))) LO(1, "fast travel fade-in: unlocking the screen failed");
    }
    else { LO(1, "fast travel fade-in: the screen can't be locked"); in_t_ = 0; }
    back->lpVtbl->Release(back);
}
static void hold_frame(void)            /* (at each flip while held: the grab, darker) */
{
    DWORD dt = GetTickCount() - hold_t_, x, y;
    float f = dt >= hold_ms_ ? 0.0f : 1.0f - (float)dt / hold_ms_;
    DDSURFACEDESC2 d;
    HRESULT hr;
    /* Over once the game stops copying the grab to the screen (two frames running), or after 30 s.
       The grab is left black, so a late copy of it shows black too. */
    if (!hold_used_ && dt > 100) {
        if (++hold_idle_ >= 2) { hold_end("the world is back"); return; }
    }
    else hold_idle_ = 0;
    hold_used_ = 0;
    if (dt > 30000) { hold_end("the fade ended (time limit)"); return; }
    if (hold_done_) return;             /* (black already) */
    memset(&d, 0, sizeof d);
    d.dwSize = sizeof d;
    if (FAILED(hr = S_LOCK(hold_surf_, &d))) {
        LO(1, "fast travel fade: locking the grab = %08lx", hr);
        return;
    }
    if (d.dwWidth == hold_w_ && d.dwHeight == hold_h_) {
        DWORD m[3] = { d.ddpfPixelFormat.dwRBitMask, d.ddpfPixelFormat.dwGBitMask, d.ddpfPixelFormat.dwBBitMask };
        int sh[3] = { 0, 0, 0 }, c, i;
        for (c = 0; c < 3; c++) while (m[c] && !((m[c] >> sh[c]) & 1)) sh[c]++;
        for (i = 0; i < 65536; i++) {
            DWORD o = 0;
            for (c = 0; c < 3; c++) o |= ((DWORD)(((i & m[c]) >> sh[c]) * f + 0.5f) << sh[c]) & m[c];
            fade_lut_[i] = (WORD)o;
        }
        for (y = 0; y < hold_h_; y++) {
            WORD *row = (WORD *)((BYTE *)d.lpSurface + y * d.lPitch), *o = hold_px_ + y * hold_w_;
            for (x = 0; x < hold_w_; x++) row[x] = fade_lut_[o[x]];
        }
        if (f <= 0) hold_done_ = 1;
    }
    if (FAILED(hr = S_UNLOCK(hold_surf_))) LO(1, "fast travel fade: unlocking the grab = %08lx", hr);
}

typedef HRESULT (WINAPI *Flip_t)(void *, void *, DWORD);
static HRESULT WINAPI s_Flip(void *This, void *tgt, DWORD fl)
{
    HRESULT hr;
    if (snd_dbg_) snd_frame();
    {
        static unsigned gf;
        if (GRAB_ON) { if ((++gf & 127) == 0) L("grab: %u frames", gf); }
        else if (gf) { L("grab: over after %u frames", gf); gf = 0; }
    }
    /* A 2D-screen frame: a 2D module drew and no world module did.  While a 2D screen is up, also a frame
       only the engine itself drew in (its pointer), and a frame that looks mixed: the stack scan now and
       then finds a stale return address into a world module (land_sector, zombi) under a menu draw, and
       such a frame flashed up unscaled.  So it takes a frame with world draws and no 2D draws to leave. */
    int is2d = ui_vw_ && ui_active_ && frame_any_ &&
               (ui_mode_ ? !(frame_world_ && !frame_ui_) : (frame_ui_ && !frame_world_));
    prim_ = This;
    if (trace_)
        L("frame: 2D %d world %d any %d up %d -> %s", frame_ui_, frame_world_, frame_any_, ui_mode_,
          is2d ? "scaled" : "as drawn");
    if (dump_on_) {
        L("dump: frame ends: 2D draws %d, world draws %d, any %d, 2D screen up %d -> %s", frame_ui_, frame_world_,
          frame_any_, ui_mode_, is2d ? "scaled" : "NOT scaled");
        dump_on_--;
    }
    else if (GetAsyncKeyState(VK_F11) & 1) { L("dump: F11, the next 150 frames follow"); dump_on_ = 150; }
    if (mv_on_ && !mv_in_ && mv_paint(This)) {     /* (the engine flipping over a movie: keep it showing) */
        draws3d_ = 0;
        frame_ui_ = frame_world_ = 0;
        hr = ((Flip_t)ORIG(This, IDX(IDirectDrawSurface4Vtbl, Flip)))(This, tgt, fl);
        frame_++;
        return hr;
    }
    if (cine_band_.bottom > cine_band_.top) {
        cine_bars(This);
        SetRectEmpty(&cine_band_);
    }
    if (is2d)
        ui_upscale(This);
    if (ui_mode_ && !frame_ui_ && !frame_world_)
        LO(0, "2D screen: a frame with %s", frame_any_ ? "only the engine's own draws (scaled too)" : "no draws");
    if (frame_ui_ || frame_world_)      /* (a frame that drew nothing keeps the mode) */
        ui_mode_set(is2d);
    if (hold_on_) hold_frame();
    if (wipe_meas_ && fade_fix_) wipe_measure(This);       /* (before the fade-in: the game's own) */
    if (in_t_) fade_in_frame(This);
    draws3d_ = 0;
    frame_ui_ = frame_world_ = frame_any_ = 0;
    hr = ((Flip_t)ORIG(This, IDX(IDirectDrawSurface4Vtbl, Flip)))(This, tgt, fl);
    frame_++;
    if (FAILED(hr)) LO(1, "Flip fl %08lx = %08lx", fl, hr);
    return hr;
}
typedef HRESULT (WINAPI *GetDC_t)(void *, HDC *);
static HRESULT WINAPI s_GetDC(void *This, HDC *dc)
{
    HRESULT hr = ((GetDC_t)ORIG(This, IDX(IDirectDrawSurface4Vtbl, GetDC)))(This, dc);
    char a[64];
    surf_s(This, a);
    LO(FAILED(hr), "GetDC %s = %08lx", a, hr);
    if (dump_on_) L("  dump: GetDC %s", a);
    if (GRAB_ON) L("grab:   GetDC %s", a);
    return hr;
}
typedef HRESULT (WINAPI *Lock_t)(void *, RECT *, void *, DWORD, HANDLE);
static HRESULT WINAPI s_Lock(void *This, RECT *r, void *desc, DWORD fl, HANDLE h)
{
    HRESULT hr = ((Lock_t)ORIG(This, IDX(IDirectDrawSurface4Vtbl, Lock)))(This, r, desc, fl, h);
    char a[64], c[48];
    surf_s(This, a); rect_s(r, c);
    LO(FAILED(hr), "Lock %s %s fl %08lx = %08lx", a, c, fl, hr);
    if (dump_on_) { MR *m = (MR *)draw_from("Lock", (void **)_AddressOfReturnAddress()); L("  dump: Lock %s %s by %s", a, c, m ? m->name : "?"); }
    if (GRAB_ON) { MR *m = (MR *)draw_from("Lock", (void **)_AddressOfReturnAddress()); L("grab:   Lock %s %s fl %08lx by %s", a, c, fl, m ? m->name : "?"); }
    return hr;
}
typedef HRESULT (WINAPI *GAS_t)(void *, DDSCAPS *, void **);
static HRESULT WINAPI s_GetAttached(void *This, DDSCAPS *caps, void **out)
{
    HRESULT hr = ((GAS_t)ORIG(This, IDX(IDirectDrawSurface4Vtbl, GetAttachedSurface)))(This, caps, out);
    LO(FAILED(hr), "GetAttachedSurface caps %08lx = %08lx", caps ? caps->dwCaps : 0, hr);
    if (SUCCEEDED(hr) && out && *out) hook_obj(*out, &IID_IDirectDrawSurface);
    return hr;
}

static void hook_surface(void *s, int ver)
{
    VT *t = vt_add(s, K_SURF, ver);
    patch(t, 0, any_QI);
    patch(t, IDX(IDirectDrawSurface4Vtbl, Blt), s_Blt);
    patch(t, IDX(IDirectDrawSurface4Vtbl, BltFast), s_BltFast);
    patch(t, IDX(IDirectDrawSurface4Vtbl, Flip), s_Flip);
    patch(t, IDX(IDirectDrawSurface4Vtbl, GetDC), s_GetDC);
    patch(t, IDX(IDirectDrawSurface4Vtbl, Lock), s_Lock);
    patch(t, IDX(IDirectDrawSurface4Vtbl, GetAttachedSurface), s_GetAttached);
}

/* ---- DirectDraw -------------------------------------------------------------------------------- */
typedef HRESULT (WINAPI *SCL_t)(void *, HWND, DWORD);
static HRESULT WINAPI dd_SetCoop(void *This, HWND w, DWORD fl)
{
    HRESULT hr = ((SCL_t)ORIG(This, IDX(IDirectDraw4Vtbl, SetCooperativeLevel)))(This, w, fl);
    L("SetCooperativeLevel %p fl %08lx = %08lx", w, fl, hr);
    return hr;
}
typedef HRESULT (WINAPI *SDM1_t)(void *, DWORD, DWORD, DWORD);
static HRESULT WINAPI dd_SetMode1(void *This, DWORD w, DWORD h, DWORD bpp)
{
    HRESULT hr = ((SDM1_t)ORIG(This, IDX(IDirectDrawVtbl, SetDisplayMode)))(This, w, h, bpp);
    L("SetDisplayMode(1) %lux%lux%lu = %08lx", w, h, bpp, hr);
    return hr;
}
typedef HRESULT (WINAPI *SDM2_t)(void *, DWORD, DWORD, DWORD, DWORD, DWORD);
static HRESULT WINAPI dd_SetMode2(void *This, DWORD w, DWORD h, DWORD bpp, DWORD hz, DWORD fl)
{
    HRESULT hr = ((SDM2_t)ORIG(This, IDX(IDirectDraw4Vtbl, SetDisplayMode)))(This, w, h, bpp, hz, fl);
    if (SUCCEEDED(hr)) { scr_w_ = (long)w; scr_h_ = (long)h; }
    L("SetDisplayMode %lux%lux%lu %luHz fl %08lx = %08lx", w, h, bpp, hz, fl, hr);
    return hr;
}
typedef HRESULT (WINAPI *CS_t)(void *, DDSURFACEDESC *, void **, IUnknown *);
static HRESULT WINAPI dd_CreateSurface(void *This, DDSURFACEDESC *d, void **out, IUnknown *o)
{
    HRESULT hr = ((CS_t)ORIG(This, IDX(IDirectDraw4Vtbl, CreateSurface)))(This, d, out, o);
    VT *t = vt_of(This);
    if (t && t->ver >= 4) dd4_ = This;
    LO(FAILED(hr), "CreateSurface(%d) fl %08lx %lux%lu caps %08lx bb %lu = %08lx", t ? t->ver : 0,
       d->dwFlags, d->dwWidth, d->dwHeight, d->ddsCaps.dwCaps, d->dwBackBufferCount, hr);
    if (SUCCEEDED(hr) && out && *out) {
        hook_surface(*out, t ? t->ver : 1);
        if (t && t->ver >= 4 && (d->dwFlags & DDSD_CAPS) && (d->ddsCaps.dwCaps & DDSCAPS_PRIMARYSURFACE) &&
            (d->ddsCaps.dwCaps & DDSCAPS_FLIP))
            prim_ = *out;
    }
    return hr;
}
static void hook_dd(void *dd, int ver)
{
    VT *t = vt_add(dd, K_DD, ver);
    patch(t, 0, any_QI);
    patch(t, IDX(IDirectDraw4Vtbl, SetCooperativeLevel), dd_SetCoop);
    patch(t, IDX(IDirectDraw4Vtbl, SetDisplayMode), ver == 1 ? (void *)dd_SetMode1 : (void *)dd_SetMode2);
    patch(t, IDX(IDirectDraw4Vtbl, CreateSurface), dd_CreateSurface);
}

/* ---- Direct3D 6 (IDirect3D3, IDirect3DDevice3, IDirect3DViewport3) ----------------------------- */
typedef HRESULT (WINAPI *CD_t)(void *, REFCLSID, void *, void **, IUnknown *);
static HRESULT WINAPI d3_CreateDevice(void *This, REFCLSID c, void *s, void **out, IUnknown *o)
{
    HRESULT hr = ((CD_t)ORIG(This, IDX(IDirect3D3Vtbl, CreateDevice)))(This, c, s, out, o);
    char a[64];
    surf_s(s, a);
    L("CreateDevice %s on %s = %08lx", guid_s(c), a, hr);
    if (SUCCEEDED(hr) && out && *out) hook_obj(*out, &IID_IDirect3DDevice3);
    return hr;
}
typedef HRESULT (WINAPI *CV_t)(void *, void **, IUnknown *);
static HRESULT WINAPI d3_CreateViewport(void *This, void **out, IUnknown *o)
{
    HRESULT hr = ((CV_t)ORIG(This, IDX(IDirect3D3Vtbl, CreateViewport)))(This, out, o);
    LO(FAILED(hr), "CreateViewport = %08lx", hr);
    if (SUCCEEDED(hr) && out && *out) hook_obj(*out, &IID_IDirect3DViewport3);
    return hr;
}

typedef HRESULT (WINAPI *ST_t)(void *, D3DTRANSFORMSTATETYPE, D3DMATRIX *);
typedef HRESULT (WINAPI *SRS_t)(void *, D3DRENDERSTATETYPE, DWORD);
static HRESULT WINAPI dv_SetRenderState(void *This, D3DRENDERSTATETYPE st, DWORD v)
{
    if (dump_on_) L("  dump: render state %d = %08lx", (int)st, v);
    return ((SRS_t)ORIG(This, IDX(IDirect3DDevice3Vtbl, SetRenderState)))(This, st, v);
}
typedef HRESULT (WINAPI *STX_t)(void *, DWORD, void *);
static HRESULT WINAPI dv_SetTexture(void *This, DWORD stage, void *tex)
{
    if (dump_on_) L("  dump: texture %lu = %p", stage, tex);
    return ((STX_t)ORIG(This, IDX(IDirect3DDevice3Vtbl, SetTexture)))(This, stage, tex);
}
static HRESULT WINAPI dv_SetTransform(void *This, D3DTRANSFORMSTATETYPE ty, D3DMATRIX *m)
{
    HRESULT hr = ((ST_t)ORIG(This, IDX(IDirect3DDevice3Vtbl, SetTransform)))(This, ty, m);
    if (ty == D3DTRANSFORMSTATE_PROJECTION && m)
        LO(FAILED(hr), "Projection [%.4f %.4f %.4f %.4f | %.4f %.4f %.4f %.4f | %.4f %.4f %.4f %.4f | "
           "%.4f %.4f %.4f %.4f] = %08lx", m->_11, m->_12, m->_13, m->_14, m->_21, m->_22, m->_23,
           m->_24, m->_31, m->_32, m->_33, m->_34, m->_41, m->_42, m->_43, m->_44, hr);
    else if (FAILED(hr))
        LO(1, "SetTransform %d = %08lx", ty, hr);
    return hr;
}
typedef HRESULT (WINAPI *SRT_t)(void *, void *, DWORD);
static HRESULT WINAPI dv_SetRenderTarget(void *This, void *s, DWORD fl)
{
    HRESULT hr = ((SRT_t)ORIG(This, IDX(IDirect3DDevice3Vtbl, SetRenderTarget)))(This, s, fl);
    char a[64];
    surf_s(s, a);
    LO(FAILED(hr), "SetRenderTarget %s = %08lx", a, hr);
    return hr;
}
typedef HRESULT (WINAPI *V_t)(void *);
static HRESULT WINAPI dv_BeginScene(void *This)
{
    HRESULT hr = ((V_t)ORIG(This, IDX(IDirect3DDevice3Vtbl, BeginScene)))(This);
    if (FAILED(hr)) LO(1, "BeginScene = %08lx", hr);
    return hr;
}
static HRESULT WINAPI dv_EndScene(void *This)
{
    HRESULT hr = ((V_t)ORIG(This, IDX(IDirect3DDevice3Vtbl, EndScene)))(This);
    scenes_++;
    if (FAILED(hr)) LO(1, "EndScene = %08lx", hr);
    return hr;
}
typedef HRESULT (WINAPI *DP_t)(void *, D3DPRIMITIVETYPE, DWORD, void *, DWORD, DWORD);
static HRESULT WINAPI dv_DrawPrimitive(void *This, D3DPRIMITIVETYPE pt, DWORD fvf, void *v, DWORD n, DWORD fl)
{
    void *mod = draw_from("DrawPrimitive", (void **)_AddressOfReturnAddress());
    HRESULT hr = ((DP_t)ORIG(This, IDX(IDirect3DDevice3Vtbl, DrawPrimitive)))(This, pt, fvf,
                                                                              v, n, fl);
    vbox(mod, fvf, v, n);
    LO(FAILED(hr), "DrawPrimitive type %d fvf %03lx%s fl %08lx = %08lx", pt, fvf,
       (fvf & D3DFVF_POSITION_MASK) == D3DFVF_XYZRHW ? " (2D)" : "", fl, hr);
    return hr;
}
typedef HRESULT (WINAPI *DIP_t)(void *, D3DPRIMITIVETYPE, DWORD, void *, DWORD, WORD *, DWORD, DWORD);
static HRESULT WINAPI dv_DrawIndexed(void *This, D3DPRIMITIVETYPE pt, DWORD fvf, void *v, DWORD nv, WORD *ix,
                                     DWORD ni, DWORD fl)
{
    void *mod = draw_from("DrawIndexedPrimitive", (void **)_AddressOfReturnAddress());
    HRESULT hr = ((DIP_t)ORIG(This, IDX(IDirect3DDevice3Vtbl, DrawIndexedPrimitive)))(This, pt, fvf,
                                                                    v, nv, ix, ni, fl);
    vbox(mod, fvf, v, nv);
    LO(FAILED(hr), "DrawIndexedPrimitive type %d fvf %03lx%s fl %08lx = %08lx", pt, fvf,
       (fvf & D3DFVF_POSITION_MASK) == D3DFVF_XYZRHW ? " (2D)" : "", fl, hr);
    return hr;
}
/* vertex-buffer draws: counted as 3D (their format is the buffer's, logged once per shape) */
typedef HRESULT (WINAPI *DPVB_t)(void *, D3DPRIMITIVETYPE, void *, DWORD, DWORD, DWORD);
static HRESULT WINAPI dv_DrawPrimitiveVB(void *This, D3DPRIMITIVETYPE pt, void *vb, DWORD a, DWORD n, DWORD fl)
{
    HRESULT hr = ((DPVB_t)ORIG(This, IDX(IDirect3DDevice3Vtbl, DrawPrimitiveVB)))(This, pt, vb, a, n, fl);
    { MR *m = (MR *)draw_from("DrawPrimitiveVB", (void **)_AddressOfReturnAddress());
      if (dump_on_) L("  dump: %s DrawPrimitiveVB %lu verts", m ? m->name : "?", n); }
    LO(FAILED(hr), "DrawPrimitiveVB type %d = %08lx", pt, hr);
    return hr;
}
typedef HRESULT (WINAPI *DIPVB_t)(void *, D3DPRIMITIVETYPE, void *, WORD *, DWORD, DWORD);
static HRESULT WINAPI dv_DrawIndexedVB(void *This, D3DPRIMITIVETYPE pt, void *vb, WORD *ix, DWORD n, DWORD fl)
{
    HRESULT hr = ((DIPVB_t)ORIG(This, IDX(IDirect3DDevice3Vtbl, DrawIndexedPrimitiveVB)))(This, pt, vb, ix, n, fl);
    { MR *m = (MR *)draw_from("DrawIndexedPrimitiveVB", (void **)_AddressOfReturnAddress());
      if (dump_on_) L("  dump: %s DrawIndexedPrimitiveVB %lu indices", m ? m->name : "?", n); }
    LO(FAILED(hr), "DrawIndexedPrimitiveVB type %d = %08lx", pt, hr);
    return hr;
}

typedef HRESULT (WINAPI *SVP2_t)(void *, D3DVIEWPORT2 *);
static HRESULT WINAPI vp_SetViewport2(void *This, D3DVIEWPORT2 *v)
{
    HRESULT hr = ((SVP2_t)ORIG(This, IDX(IDirect3DViewport3Vtbl, SetViewport2)))(This, v);
    if (v)
        LO(FAILED(hr), "SetViewport2 %lu,%lu %lux%lu clip %.3f,%.3f %.3fx%.3f z %.2f-%.2f = %08lx", v->dwX,
           v->dwY, v->dwWidth, v->dwHeight, v->dvClipX, v->dvClipY, v->dvClipWidth, v->dvClipHeight,
           v->dvMinZ, v->dvMaxZ, hr);
    return hr;
}
typedef HRESULT (WINAPI *SVP_t)(void *, D3DVIEWPORT *);
static HRESULT WINAPI vp_SetViewport(void *This, D3DVIEWPORT *v)
{
    HRESULT hr = ((SVP_t)ORIG(This, IDX(IDirect3DViewport3Vtbl, SetViewport)))(This, v);
    if (v)
        LO(FAILED(hr), "SetViewport %lu,%lu %lux%lu scale %.2f,%.2f max %.3f,%.3f = %08lx", v->dwX, v->dwY,
           v->dwWidth, v->dwHeight, v->dvScaleX, v->dvScaleY, v->dvMaxX, v->dvMaxY, hr);
    return hr;
}
typedef HRESULT (WINAPI *CLR_t)(void *, DWORD, D3DRECT *, DWORD);
static HRESULT WINAPI vp_Clear(void *This, DWORD n, D3DRECT *r, DWORD fl)
{
    HRESULT hr = ((CLR_t)ORIG(This, IDX(IDirect3DViewport3Vtbl, Clear)))(This, n, r, fl);
    if (r && n)
        LO(FAILED(hr), "Clear %lu rects first (%ld,%ld-%ld,%ld) fl %lx = %08lx", n, r->x1, r->y1, r->x2,
           r->y2, fl, hr);
    return hr;
}

static void hook_obj(void *obj, REFIID iid)
{
    VT *t;
    if (IsEqualGUID(iid, &IID_IDirectDraw)) hook_dd(obj, 1);
    else if (IsEqualGUID(iid, &IID_IDirectDraw2)) hook_dd(obj, 2);
    else if (IsEqualGUID(iid, &IID_IDirectDraw4)) hook_dd(obj, 4);
    else if (IsEqualGUID(iid, &IID_IDirectDraw7)) hook_dd(obj, 7);
    else if (IsEqualGUID(iid, &IID_IDirectDrawSurface) || IsEqualGUID(iid, &IID_IDirectDrawSurface2) ||
             IsEqualGUID(iid, &IID_IDirectDrawSurface3)) hook_surface(obj, 1);
    else if (IsEqualGUID(iid, &IID_IDirectDrawSurface4)) hook_surface(obj, 4);
    else if (IsEqualGUID(iid, &IID_IDirectDrawSurface7)) hook_surface(obj, 7);
    else if (IsEqualGUID(iid, &IID_IDirect3D3)) {
        t = vt_add(obj, K_D3D, 3);
        patch(t, 0, any_QI);
        patch(t, IDX(IDirect3D3Vtbl, CreateDevice), d3_CreateDevice);
        patch(t, IDX(IDirect3D3Vtbl, CreateViewport), d3_CreateViewport);
    }
    else if (IsEqualGUID(iid, &IID_IDirect3DDevice3)) {
        t = vt_add(obj, K_DEV, 3);
        patch(t, IDX(IDirect3DDevice3Vtbl, SetTransform), dv_SetTransform);
        patch(t, IDX(IDirect3DDevice3Vtbl, SetRenderState), dv_SetRenderState);
        patch(t, IDX(IDirect3DDevice3Vtbl, SetTexture), dv_SetTexture);
        patch(t, IDX(IDirect3DDevice3Vtbl, SetRenderTarget), dv_SetRenderTarget);
        patch(t, IDX(IDirect3DDevice3Vtbl, BeginScene), dv_BeginScene);
        patch(t, IDX(IDirect3DDevice3Vtbl, EndScene), dv_EndScene);
        patch(t, IDX(IDirect3DDevice3Vtbl, DrawPrimitive), dv_DrawPrimitive);
        patch(t, IDX(IDirect3DDevice3Vtbl, DrawIndexedPrimitive), dv_DrawIndexed);
        patch(t, IDX(IDirect3DDevice3Vtbl, DrawPrimitiveVB), dv_DrawPrimitiveVB);
        patch(t, IDX(IDirect3DDevice3Vtbl, DrawIndexedPrimitiveVB), dv_DrawIndexedVB);
    }
    else if (IsEqualGUID(iid, &IID_IDirect3DViewport3)) {
        t = vt_add(obj, K_VP, 3);
        patch(t, IDX(IDirect3DViewport3Vtbl, SetViewport), vp_SetViewport);
        patch(t, IDX(IDirect3DViewport3Vtbl, SetViewport2), vp_SetViewport2);
        patch(t, IDX(IDirect3DViewport3Vtbl, Clear), vp_Clear);
    }
}

/* ---- COM class factory (the game gets DirectDraw through CoCreateInstance) ---------------------- */
typedef HRESULT (WINAPI *CI_t)(void *, IUnknown *, REFIID, void **);
static HRESULT WINAPI cf_CreateInstance(void *This, IUnknown *o, REFIID iid, void **out)
{
    HRESULT hr = ((CI_t)ORIG(This, 3))(This, o, iid, out);
    L("ClassFactory CreateInstance %s = %08lx", guid_s(iid), hr);
    if (SUCCEEDED(hr) && out && *out) hook_obj(*out, iid);
    return hr;
}

/* ---- exports ----------------------------------------------------------------------------------- */
static HMODULE real_;
static FARPROC rp(const char *n) { return real_ ? GetProcAddress(real_, n) : NULL; }

HRESULT WINAPI DirectDrawCreate(GUID *g, void **out, IUnknown *o)
{
    typedef HRESULT (WINAPI *f_t)(GUID *, void **, IUnknown *);
    f_t f = (f_t)rp("DirectDrawCreate");
    HRESULT hr = f ? f(g, out, o) : E_FAIL;
    L("DirectDrawCreate device %s = %08lx", g == NULL ? "NULL (primary)" : (ULONG_PTR)g < 0x10000 ?
      "special" : guid_s(g), hr);
    if (SUCCEEDED(hr) && out && *out) hook_dd(*out, 1);
    return hr;
}
HRESULT WINAPI DirectDrawCreateEx(GUID *g, void **out, REFIID iid, IUnknown *o)
{
    typedef HRESULT (WINAPI *f_t)(GUID *, void **, REFIID, IUnknown *);
    f_t f = (f_t)rp("DirectDrawCreateEx");
    HRESULT hr = f ? f(g, out, iid, o) : E_FAIL;
    L("DirectDrawCreateEx %s = %08lx", guid_s(iid), hr);
    if (SUCCEEDED(hr) && out && *out) hook_obj(*out, iid);
    return hr;
}
HRESULT WINAPI DirectDrawCreateClipper(DWORD fl, void **out, IUnknown *o)
{
    typedef HRESULT (WINAPI *f_t)(DWORD, void **, IUnknown *);
    f_t f = (f_t)rp("DirectDrawCreateClipper");
    return f ? f(fl, out, o) : E_FAIL;
}
static LPDDENUMCALLBACKA enum_cb_;
static int enum_n_;
/* the game's callback is called with the stack pointer saved and put back afterwards, so it works
   whether it cleans up its arguments (stdcall, as DirectDraw expects) or not (cdecl) */
static BOOL call_enum_cb(void *cb, GUID *g, LPSTR desc, LPSTR name, LPVOID ctx)
{
    BOOL r;
    __asm {
        mov esi, esp
        push ctx
        push name
        push desc
        push g
        call cb
        mov esp, esi
        mov r, eax
    }
    return r;
}
static BOOL WINAPI enum_tap(GUID *g, LPSTR desc, LPSTR name, LPVOID ctx)
{
    BOOL r = call_enum_cb((void *)enum_cb_, g, desc, name, ctx);
    L("  enum #%d %s \"%s\" \"%s\" -> %s", enum_n_++, g ? guid_s(g) : "NULL", desc ? desc : "",
      name ? name : "", r ? "continue" : "stop");
    return r;
}
HRESULT WINAPI DirectDrawEnumerateA(void *cb, void *ctx)
{
    typedef HRESULT (WINAPI *f_t)(void *, void *);
    f_t f = (f_t)rp("DirectDrawEnumerateA");
    HRESULT hr;
    L("DirectDrawEnumerateA");
    enum_cb_ = (LPDDENUMCALLBACKA)cb;
    enum_n_ = 0;
    hr = f ? f((void *)enum_tap, ctx) : E_FAIL;
    L("DirectDrawEnumerateA = %08lx", hr);
    return hr;
}
HRESULT WINAPI DirectDrawEnumerateW(void *cb, void *ctx)
{
    typedef HRESULT (WINAPI *f_t)(void *, void *);
    f_t f = (f_t)rp("DirectDrawEnumerateW");
    return f ? f(cb, ctx) : E_FAIL;
}
HRESULT WINAPI DirectDrawEnumerateExA(void *cb, void *ctx, DWORD fl)
{
    typedef HRESULT (WINAPI *f_t)(void *, void *, DWORD);
    f_t f = (f_t)rp("DirectDrawEnumerateExA");
    return f ? f(cb, ctx, fl) : E_FAIL;
}
HRESULT WINAPI DirectDrawEnumerateExW(void *cb, void *ctx, DWORD fl)
{
    typedef HRESULT (WINAPI *f_t)(void *, void *, DWORD);
    f_t f = (f_t)rp("DirectDrawEnumerateExW");
    return f ? f(cb, ctx, fl) : E_FAIL;
}
HRESULT WINAPI DllGetClassObject(REFCLSID c, REFIID iid, void **out)
{
    typedef HRESULT (WINAPI *f_t)(REFCLSID, REFIID, void **);
    f_t f = (f_t)rp("DllGetClassObject");
    HRESULT hr = f ? f(c, iid, out) : CLASS_E_CLASSNOTAVAILABLE;
    L("DllGetClassObject %s %s = %08lx", guid_s(c), guid_s(iid), hr);
    if (SUCCEEDED(hr) && out && *out) {
        VT *t = vt_add(*out, K_CF, 0);
        patch(t, 3, cf_CreateInstance);
    }
    return hr;
}
HRESULT WINAPI DllCanUnloadNow(void)
{
    return S_FALSE;                     /* (stay: our patches live in the real DLL's vtables) */
}

/* ---- the rest of ddraw.dll's exports, passed straight on.  Needed: d3dim.dll (Direct3D 6) imports
   ddraw's internal ones (the thread lock, DDInternalLock...), and as this module IS "ddraw.dll" in the
   process, without them Direct3D can't load (QI for IDirect3D3 answers E_NOINTERFACE). */
#define PASS(n) static FARPROC p_##n; __declspec(naked) void n##_pass(void) { __asm jmp dword ptr [p_##n] }
PASS(AcquireDDThreadLock) PASS(CompleteCreateSysmemSurface) PASS(D3DParseUnknownCommand)
PASS(DDGetAttachedSurfaceLcl) PASS(DDInternalLock) PASS(DDInternalUnlock) PASS(DSoundHelp)
PASS(GetDDSurfaceLocal) PASS(GetOLEThunkData) PASS(GetSurfaceFromDC) PASS(RegisterSpecialCase)
PASS(ReleaseDDThreadLock) PASS(SetAppCompatData)
static void pass_init(void)          /* (what the chained DLL lacks comes from Windows' own) */
{
    char sys[MAX_PATH];
    HMODULE s;
    GetSystemDirectoryA(sys, MAX_PATH);
    strcat(sys, "\\ddraw.dll");
    s = LoadLibraryA(sys);
#define R(n) p_##n = rp(#n); if (!p_##n && s) p_##n = GetProcAddress(s, #n); if (!p_##n) L("no %s", #n)
    R(AcquireDDThreadLock); R(CompleteCreateSysmemSurface); R(D3DParseUnknownCommand);
    R(DDGetAttachedSurfaceLcl); R(DDInternalLock); R(DDInternalUnlock); R(DSoundHelp);
    R(GetDDSurfaceLocal); R(GetOLEThunkData); R(GetSurfaceFromDC); R(RegisterSpecialCase);
    R(ReleaseDDThreadLock); R(SetAppCompatData);
#undef R
}

/* ---- the game's own imports (IAT): its error boxes and COM creations ---------------------------- */
static void **iat_slot(HMODULE m, const char *dll, const char *fn)
{
    BYTE *b = (BYTE *)m;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
    IMAGE_DATA_DIRECTORY *d = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    IMAGE_IMPORT_DESCRIPTOR *im;
    if (!d->VirtualAddress) return NULL;
    for (im = (IMAGE_IMPORT_DESCRIPTOR *)(b + d->VirtualAddress); im->Name; im++) {
        IMAGE_THUNK_DATA *names, *slots;
        if (_stricmp((char *)(b + im->Name), dll)) continue;
        names = (IMAGE_THUNK_DATA *)(b + (im->OriginalFirstThunk ? im->OriginalFirstThunk : im->FirstThunk));
        slots = (IMAGE_THUNK_DATA *)(b + im->FirstThunk);
        for (; names->u1.AddressOfData; names++, slots++) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            if (!strcmp((char *)((IMAGE_IMPORT_BY_NAME *)(b + names->u1.AddressOfData))->Name, fn))
                return (void **)&slots->u1.Function;
        }
    }
    return NULL;
}
static void *iat_hook(const char *dll, const char *fn, void *hook)
{
    void **s = iat_slot(GetModuleHandleA(NULL), dll, fn), *old;
    DWORD pr;
    if (!s) { L("IAT %s!%s not found", dll, fn); return NULL; }
    old = *s;
    VirtualProtect(s, sizeof(void *), PAGE_READWRITE, &pr);
    *s = hook;
    VirtualProtect(s, sizeof(void *), pr, &pr);
    return old;
}

typedef int (WINAPI *MBA_t)(HWND, LPCSTR, LPCSTR, UINT);
static MBA_t real_mba_;
static int WINAPI my_MessageBoxA(HWND w, LPCSTR text, LPCSTR cap, UINT ty)
{
    void **fp;
    int i;
    L("MessageBox \"%s\": \"%s\" from %p", cap ? cap : "", text ? text : "", _ReturnAddress());
    __asm mov fp, ebp
    for (i = 0; i < 8 && fp && !IsBadReadPtr(fp, 8); i++, fp = (void **)fp[0])
        L("  frame %d ret %p", i, fp[1]);
    return real_mba_(w, text, cap, ty);
}
typedef HRESULT (WINAPI *CCI_t)(REFCLSID, LPUNKNOWN, DWORD, REFIID, LPVOID *);
static CCI_t real_cci_;
static HRESULT WINAPI my_CoCreateInstance(REFCLSID c, LPUNKNOWN o, DWORD ctx, REFIID iid, LPVOID *out)
{
    HRESULT hr;
    if (IsEqualGUID(c, &CLSID_DirectDraw) || IsEqualGUID(c, &CLSID_DirectDraw7) ||
        IsEqualGUID(c, &CLSID_DirectDrawClipper)) {
        /* COM would load Windows' ddraw.dll by its registered path, past this DLL and whatever it
           chains to (dgVoodoo): make DirectDraw objects through the chain instead */
        IClassFactory *cf = NULL;
        hr = DllGetClassObject(c, &IID_IClassFactory, (void **)&cf);
        if (SUCCEEDED(hr)) {
            hr = cf->lpVtbl->CreateInstance(cf, o, iid, out);
            cf->lpVtbl->Release(cf);
        }
        L("CoCreateInstance %s %s (through the chain) = %08lx from %p", guid_s(c), guid_s(iid), hr,
          _ReturnAddress());
        return hr;
    }
    hr = real_cci_(c, o, ctx, iid, out);
    L("CoCreateInstance %s %s = %08lx from %p", guid_s(c), guid_s(iid), hr, _ReturnAddress());
    if (SUCCEEDED(hr) && out && *out) hook_obj(*out, iid);
    return hr;
}

/* the engine's own cursor handling (logged: the menu's pointer only ever saw the middle of the screen) */
typedef BOOL (WINAPI *SCP_t)(int, int);
static SCP_t real_scp_;
static BOOL WINAPI my_SetCursorPos(int x, int y)
{
    LO(0, "engine SetCursorPos %d,%d", x, y);
    return real_scp_(x, y);
}
typedef BOOL (WINAPI *CC_t)(const RECT *);
static CC_t real_cc_;
static RECT eng_clip_;                  /* the engine's own cursor clip, put back after a 2D screen */
static int eng_clip_set_, ui_mode_;
static BOOL WINAPI my_ClipCursor(const RECT *r)
{
    char b[48];
    rect_s(r, b);
    LO(0, "engine ClipCursor %s%s", b, ui_mode_ ? " (kept for later: a 2D screen is up)" : "");
    eng_clip_set_ = r != NULL;
    if (r) eng_clip_ = *r;
    return ui_mode_ ? TRUE : real_cc_(r);
}

/* ---- 2D screens ---------------------------------------------------------------------------------
   The 2D modules lay their screens out from 800x600 coordinates (RESOURCE\INI\*.ini) scaled by the
   screen size, which they ask the engine for once (ENGINE.exe 00401F40, slot 0x74 of the vtable at
   004316E8; GOG 1.06).  At 2560x1440 that stretches them to 16:9, and the travel map's view (587x484
   at 800x600) outgrows its fixed 1200x900 picture.  So those modules are told a 4:3 size (1440x1080,
   where the map's view fits the picture); they draw into that corner of the back buffer, and on frames
   with no 3D the corner is scaled up to the full height, centred.  Their GetCursorPos is mapped back. */
#define GSS_SLOT ((void **)0x0043175C)
#define GSS_ORIG ((void *)0x00401F40)
typedef void (WINAPI *GSS_t)(int *);
static GSS_t real_gss_;
static const char *const ui_mods_[] = { "MAP.dll", "MENU.dll", "STATUS.dll", "TOWN.dll", "RANSACK.dll",
                                        "INTRODUCTION.dll", "INTRODUCTION_NEW.dll", NULL };
static void ui_disp(long *x, long *w)   /* the 4:3 area the 2D screens are shown in */
{
    *w = scr_h_ * ui_vw_ / ui_vh_;
    if (*w > scr_w_) *w = scr_w_;
    *x = (scr_w_ - *w) / 2;
}
static void ui_map(long *x, long *y)    /* a real screen position -> the 2D screens' 4:3 space */
{
    long x0, w;
    if (!ui_vw_ || !scr_h_) return;
    ui_disp(&x0, &w);
    *x = (*x - x0) * ui_vw_ / w;
    *y = *y * ui_vh_ / scr_h_;
    if (*x < 0) *x = 0;
    if (*x >= ui_vw_) *x = ui_vw_ - 1;
    if (*y < 0) *y = 0;
    if (*y >= ui_vh_) *y = ui_vh_ - 1;
}
typedef BOOL (WINAPI *GCP_t)(POINT *);
static GCP_t real_gcp_;
static BOOL WINAPI ui_GetCursorPos(POINT *p)         /* (the 2D modules' own: always mapped) */
{
    BOOL r = real_gcp_(p);
    if (r && p) ui_map(&p->x, &p->y);
    return r;
}
/* The engine's mouse messages (the menu's pointer and clicks come from them): mapped while a 2D screen
   is up, and the cursor is kept inside the 4:3 picture then. */
typedef BOOL (WINAPI *PM_t)(MSG *, HWND, UINT, UINT, UINT);
static PM_t real_pm_;
static BOOL WINAPI my_PeekMessageA(MSG *m, HWND w, UINT a, UINT b, UINT fl)
{
    BOOL r;
    if (mv_on_) mv_tick();
    r = real_pm_(m, w, a, b, fl);
    if (r && m && ui_mode_ && m->message >= WM_MOUSEFIRST && m->message <= WM_MOUSELAST &&
        m->message != WM_MOUSEWHEEL) {
        long x = (short)LOWORD(m->lParam), y = (short)HIWORD(m->lParam);
        ui_map(&x, &y);
        m->lParam = MAKELPARAM(x, y);
    }
    return r;
}
static void ui_mode_set(int on)
{
    if (on == ui_mode_) return;
    ui_mode_ = on;
    if (on) {
        RECT r;
        long x0, w;
        ui_disp(&x0, &w);
        SetRect(&r, x0, 0, x0 + w, scr_h_);
        real_cc_(&r);
    }
    else
        real_cc_(eng_clip_set_ ? &eng_clip_ : NULL);
    LO(0, "%s", on ? "2D screen up: mouse mapped and kept in the 4:3 picture" : "back to the 3D world");
}
static void WINAPI my_gss(int *out)
{
    HMODULE m = NULL;
    char name[MAX_PATH] = "?", *b;
    int i, is2d = 0;
    real_gss_(out);
    mods_refresh();                     /* (a module asking has just been loaded) */
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)_ReturnAddress(), &m))
        GetModuleFileNameA(m, name, MAX_PATH);
    b = strrchr(name, '\\');
    b = b ? b + 1 : name;
    for (i = 0; ui_mods_[i]; i++)
        if (!_stricmp(b, ui_mods_[i])) is2d = 1;
    LO(0, "screen size asked by %s: %dx%d%s", b, out[0], out[1], is2d && ui_vw_ ? " -> told the 4:3 size" : "");
    if (is2d && ui_vw_) {
        void **s = iat_slot(m, "USER32.dll", "GetCursorPos");
        DWORD pr;
        out[0] = ui_vw_;
        out[1] = ui_vh_;
        ui_active_ = 1;
        if (s && *s != (void *)ui_GetCursorPos) {
            if (!real_gcp_) real_gcp_ = (GCP_t)*s;
            VirtualProtect(s, sizeof(void *), PAGE_READWRITE, &pr);
            *s = (void *)ui_GetCursorPos;
            VirtualProtect(s, sizeof(void *), pr, &pr);
        }
    }
}
static void ui_init(void)
{
    DWORD pr;
    if (!ui_vw_) return;
    if (IsBadReadPtr(GSS_SLOT, 4) || *GSS_SLOT != GSS_ORIG) {
        L("2D screens: the engine isn't GOG 1.06 as expected (slot %p), left as they are", GSS_SLOT);
        ui_vw_ = 0;
        return;
    }
    real_gss_ = (GSS_t)GSS_ORIG;
    VirtualProtect(GSS_SLOT, sizeof(void *), PAGE_READWRITE, &pr);
    *GSS_SLOT = (void *)my_gss;
    VirtualProtect(GSS_SLOT, sizeof(void *), pr, &pr);
    L("2D screens at %dx%d, scaled up", ui_vw_, ui_vh_);
}

/* Which game module a draw comes from: the engine draws everything as transformed (2D) vertices, so
   a frame's kind can't be told from the draws themselves.  The stack is scanned for the first return
   address inside the code of a MODULES\*.dll (the engine's own and Windows' don't count). */
static MR mr_[160];
static int nmr_;
static void mods_refresh(void)
{
    HMODULE hs[512];
    DWORD need, i;
    int k, j;
    nmr_ = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), hs, sizeof hs, &need)) return;
    for (i = 0; i < need / sizeof(HMODULE) && nmr_ < 160; i++) {
        char p[MAX_PATH], *b;
        BYTE *base = (BYTE *)hs[i];
        IMAGE_NT_HEADERS *nt;
        IMAGE_SECTION_HEADER *sh;
        GetModuleFileNameA(hs[i], p, MAX_PATH);
        {
            char u[MAX_PATH];
            lstrcpynA(u, p, MAX_PATH);
            _strupr(u);
            if (!strstr(u, "\\MODULES\\")) continue;
        }
        b = strrchr(p, '\\') + 1;
        nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
        sh = IMAGE_FIRST_SECTION(nt);
        for (j = 0; j < nt->FileHeader.NumberOfSections; j++, sh++)
            if (sh->Characteristics & IMAGE_SCN_CNT_CODE) {
                MR *r = &mr_[nmr_++];
                r->lo = base + sh->VirtualAddress;
                r->hi = r->lo + sh->Misc.VirtualSize;
                lstrcpynA(r->name, b, sizeof r->name);
                r->ui = 0;
                for (k = 0; ui_mods_[k]; k++)
                    if (!_stricmp(b, ui_mods_[k])) r->ui = 1;
                break;
            }
    }
}
static MR *mod_of(void *a)
{
    int i;
    for (i = 0; i < nmr_; i++)
        if ((BYTE *)a >= mr_[i].lo && (BYTE *)a < mr_[i].hi) return &mr_[i];
    return NULL;
}
static void *draw_from(const char *what, void **sp)
{
    static int refreshed;
    int i;
    MR *m = NULL;
    frame_any_++;
    if (!refreshed || (frame_ & 255) == 0 && refreshed != (int)frame_ + 1) {   /* (modules come and go) */
        mods_refresh();
        refreshed = (int)frame_ + 1;
    }
    {
        void **top = (void **)((NT_TIB *)NtCurrentTeb())->StackBase;     /* (never read past the stack) */
        for (i = 0; i < 64 && !m && sp + i < top; i++)
            m = mod_of(sp[i]);
    }
    if (dump_on_) L("  dump: %s from %s", what, m ? m->name : "(engine)");
    if (!m) return NULL;
    if (m->ui) frame_ui_ = 1;
    else if (_stricmp(m->name, "CORE.dll")) frame_world_ = 1;
    LO(0, "draws: %s from %s%s", what, m->name, m->ui ? " (2D screen)" : "");
    return m;
}
static void vbox(void *mod, DWORD fvf, void *v, DWORD n)   /* a 2D module's draw: the area it covers */
{
    MR *m = (MR *)mod;
    DWORD stride, i;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    if (!v || !n || (fvf & D3DFVF_POSITION_MASK) != D3DFVF_XYZRHW) return;
    stride = 16 + (fvf & D3DFVF_DIFFUSE ? 4 : 0) + (fvf & D3DFVF_SPECULAR ? 4 : 0) + ((fvf >> 8) & 15) * 8;
    for (i = 0; i < n; i++) {
        float *p = (float *)((BYTE *)v + i * stride);
        if (p[0] < x0) x0 = p[0];
        if (p[0] > x1) x1 = p[0];
        if (p[1] < y0) y0 = p[1];
        if (p[1] > y1) y1 = p[1];
    }
    if (dump_on_) {           /* (one whole 2D-screen frame, every draw, for measuring) */
        POINT c;
        GetCursorPos(&c);
        L("  dump: %s %d verts, box %.1f,%.1f-%.1f,%.1f (%.0fx%.0f) z %.3f rhw %.3f; colour %08lx; fvf %lx; "
          "cursor %ld,%ld", m ? m->name : "(engine)", (int)n, x0, y0, x1, y1, x1 - x0, y1 - y0, ((float *)v)[2],
          ((float *)v)[3], fvf & D3DFVF_DIFFUSE ? ((DWORD *)v)[4] : 0, fvf, c.x, c.y);
    }
    if (!m || !m->ui) return;
    LO(0, "  %s 2D draw: %d verts, size %dx%d (about %d,%d)", m->name, (int)n, (int)(x1 - x0), (int)(y1 - y0),
       (int)x0 / 100 * 100, (int)y0 / 100 * 100);
}

static void *ui_tmp_;
static void ui_upscale(void *primary)
{
    IDirectDrawSurface4 *p = (IDirectDrawSurface4 *)primary, *back = NULL, *tmp;
    DDSCAPS2 caps;
    RECT rv, rd;
    DDBLTFX fx;
    Blt_t blt;
    long x0, w;
    if (!dd4_ || !scr_h_) return;
    memset(&caps, 0, sizeof caps);
    caps.dwCaps = DDSCAPS_BACKBUFFER;
    if (FAILED(p->lpVtbl->GetAttachedSurface(p, &caps, &back)) || !back) return;
    if (!ui_tmp_) {
        DDSURFACEDESC2 d;
        HRESULT hr;
        memset(&d, 0, sizeof d);
        d.dwSize = sizeof d;
        d.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT;
        d.dwWidth = ui_vw_;
        d.dwHeight = ui_vh_;
        d.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN | DDSCAPS_VIDEOMEMORY;
        hr = ((CS_t)ORIG(dd4_, IDX(IDirectDraw4Vtbl, CreateSurface)))(dd4_, (DDSURFACEDESC *)&d, &ui_tmp_, NULL);
        L("2D screens: scratch surface %dx%d = %08lx", ui_vw_, ui_vh_, hr);
        if (FAILED(hr)) { ui_tmp_ = NULL; ui_vw_ = 0; back->lpVtbl->Release(back); return; }
    }
    tmp = (IDirectDrawSurface4 *)ui_tmp_;
    blt = (Blt_t)ORIG(back, IDX(IDirectDrawSurface4Vtbl, Blt));
    ui_disp(&x0, &w);
    SetRect(&rv, 0, 0, ui_vw_, ui_vh_);
    SetRect(&rd, x0, 0, x0 + w, scr_h_);
    memset(&fx, 0, sizeof fx);
    fx.dwSize = sizeof fx;
    fx.dwFillColor = 0;
    up_hr_ = blt(tmp, &rv, back, &rv, DDBLT_WAIT, NULL);
    if (FAILED(up_hr_)) { LO(1, "2D frame: copying the corner = %08lx", up_hr_); back->lpVtbl->Release(back); return; }
    blt(back, NULL, NULL, NULL, DDBLT_COLORFILL | DDBLT_WAIT, &fx);
    up_hr_ = blt(back, &rd, tmp, &rv, DDBLT_WAIT, NULL);
    LO(FAILED(up_hr_), "2D frame: %dx%d scaled to (%ld,%ld-%ld,%ld) = %08lx", ui_vw_, ui_vh_, rd.left, rd.top,
       rd.right, rd.bottom, up_hr_);
    if (trace_) L("  scaled: %08lx", up_hr_);
    back->lpVtbl->Release(back);
}

/* ---- Hor+ field of view -----------------------------------------------------------------------
   ENGINE.exe 0x40B580 (thiscall: float fov, float w, float h, float cx, float cy) sets the software
   projection: focal length = w/2 * cot(fov/2), so fov is horizontal and a wider screen loses picture at
   the top and bottom (Vert-).  Its callers: the 70-degree default, the camera (spyglass zoom included),
   and a square view.  For views wider than 4:3 the angle is widened so that the vertical view is what
   4:3 would show; everything the engine derives from it (culling, clipping) follows. */
#define CAM_FN ((BYTE *)0x0040B580)
static const BYTE cam_orig_[10] = { 0xD9, 0x44, 0x24, 0x04, 0xD8, 0x0D, 0x0C, 0x13, 0x43, 0x00 };
static void *cam_back_ = (void *)0x0040B58A;
static float cam_half_ = 0.5f;          /* (what the moved fmul reads: the engine's own 0.5) */
static int horplus_;
/* a = the engine's arguments: fov, w, h, cx, cy.
   - A letterboxed full-width view is a cutscene: staged for 4:3 (models end just out of shot), so by
     default it keeps its original framing: the view is made the 4:3 width, centred, and the sides of
     its band are blacked out at the flip (sdfix.ini [view] cutscenes=wide widens them like the game).
   - Otherwise, Hor+: the angle a 4:3 screen of the same height would have needed for this view's width. */
static int cine43_;                     /* (cine_band_: this frame's cutscene band; empty: none) */
static int travel_bars_;                /* (0: fast travel's letterbox wipe is drawn full height) */
static void cine_bars(void *primary)
{
    IDirectDrawSurface4 *p = (IDirectDrawSurface4 *)primary, *back = NULL;
    DDSCAPS2 caps;
    DDBLTFX fx;
    RECT r;
    Blt_t blt;
    memset(&caps, 0, sizeof caps);
    caps.dwCaps = DDSCAPS_BACKBUFFER;
    if (FAILED(p->lpVtbl->GetAttachedSurface(p, &caps, &back)) || !back) return;
    blt = (Blt_t)ORIG(back, IDX(IDirectDrawSurface4Vtbl, Blt));
    memset(&fx, 0, sizeof fx);
    fx.dwSize = sizeof fx;
    if (cine_band_.top < 0) cine_band_.top = 0;
    if (cine_band_.bottom > scr_h_) cine_band_.bottom = scr_h_;
    if (cine_band_.left > 0) {
        SetRect(&r, 0, cine_band_.top, cine_band_.left, cine_band_.bottom);
        blt(back, &r, NULL, NULL, DDBLT_COLORFILL | DDBLT_WAIT, &fx);
    }
    if (cine_band_.right < scr_w_) {
        SetRect(&r, cine_band_.right, cine_band_.top, scr_w_, cine_band_.bottom);
        LO(0, "cutscene bars beside (%ld-%ld) = %08lx", cine_band_.left, cine_band_.right,
           blt(back, &r, NULL, NULL, DDBLT_COLORFILL | DDBLT_WAIT, &fx));
    }
    back->lpVtbl->Release(back);
}
/* The near clipping plane: the engine object's +0x9C4AC (0.05 by default; modules and cameras set it),
   copied each frame into 0x437404, which the clipper uses.  Zooming the spyglass cut away your own ship
   and the water near it, in the original game too: the near plane apparently moves out as the view
   narrows.  With [view] spyglass=1 a zoomed full-screen view keeps the near plane of the unzoomed one. */
#define ENG_OBJ (*(BYTE **)0x0077DD1C)
#define NEAR_G ((float *)0x00437404)
static int spyfix_;
static float near_base_;
static void near_fix(double fov, float w, float h)
{
    float *np, n;
    if (!ENG_OBJ || !scr_w_ || (long)(w + 0.5f) != scr_w_ || (long)(h + 0.5f) != scr_h_) return;
    np = (float *)(ENG_OBJ + 0x9C4AC);
    n = *np;
    LO(0, "near plane %.3f (clipper %.3f) at fov %.0f", n, *NEAR_G, fov * 57.29578);
    if (fov * 57.29578 >= 60.0) { near_base_ = n; return; }        /* unzoomed: remember it */
    if (spyfix_ && near_base_ > 0 && n > near_base_ * 1.01f) {
        *np = near_base_;
        *NEAR_G = near_base_;
        LO(0, "  zoomed: near plane %.3f -> %.3f", n, near_base_);
    }
}
/* Fast travel at sea wipes a letterbox in over the sea view, a few pixels a frame, holds it, fades to black
   and back (the view stops while black) and wipes it out again: not a cutscene, so it keeps the widescreen
   view.  A cutscene's letterbox appears at once at its full size (1440 -> 952 high at 2560x1440).  So a
   letterbox that begins within 100 lines of the full height is a wipe, and so is one that comes back at
   the height a wipe was left at (give or take 24: the step per frame varies with the frame rate), and so is
   one that begins while fast travel's blank is up; a new letterbox begins after half a second without one. */
static DWORD lb_t_;
static int lb_wipe_;
static float lb_h_;                     /* (the height the last wipe was at) */
static int skip_wipe(float h)
{
    DWORD now = GetTickCount();
    if (!lb_t_ || now - lb_t_ > 500) {
        lb_wipe_ = h > scr_h_ - 100 || hold_on_ || (lb_h_ > 0 && fabs(h - lb_h_) <= 24);
        LO(0, "letterbox begins at %.0f high: %s", h, lb_wipe_ ? "a wipe (kept wide)" : "a cutscene");
        if (lb_wipe_ && h > scr_h_ - 100) { wipe_meas_ = 1; wipe_t_ = now; wipe_lum_ = 0; wipe_n_ = 0; }  /* (out) */
        else if (lb_wipe_ && verbose_) { wipe_meas_ = 2; wipe_t_ = now; wipe_n_ = 0; }  /* (in: logged only) */
    }
    lb_t_ = now;
    lb_h_ = lb_wipe_ ? h : 0;
    return lb_wipe_;
}
static void __stdcall cam_args(float *a)
{
    double f = a[0], ref;
    float w = a[1], h = a[2];
    near_fix(f, w, h);
    ref = (scr_h_ ? scr_h_ : h) * 4.0 / 3.0;     /* the width that height had at 4:3 */
    /* [view] travelbars=0: fast travel's letterbox wipe is drawn at the full screen height (the bars go;
       the fov is horizontal, so the view only gains at the top and bottom).  Cutscenes keep theirs. */
    if (!travel_bars_ && scr_w_ && scr_h_ && (long)(w + 0.5f) == scr_w_ && h < scr_h_ - 2 && h > scr_h_ * 0.6f &&
        !ui_mode_ && skip_wipe(h)) {
        LO(0, "fast travel: letterbox %.0f high at %.0f,%.0f drawn full height", h, a[3], a[4]);
        a[2] = h = (float)scr_h_;
        a[4] = scr_h_ / 2.0f;
    }
    /* The main menu's spinning 3D pointer is its own little view at the cursor, sized 1/20 of the REAL
       screen width (64 at 1280, 128 at 2560), while the menu around it is drawn at the 4:3 size and
       scaled up: so it came out ~2.3 times too big.  On a 2D screen it gets 1/20 of the 4:3 width. */
    if (ui_mode_ && ui_vw_ && scr_w_ && w == h && fabs(w - scr_w_ / 20.0) < 2) {
        a[1] = a[2] = (float)(ui_vw_ / 20.0);
        a[3] -= (w - a[1]) / 2;         /* (the view hangs from the cursor at its top-left: keep that corner) */
        a[4] -= (h - a[2]) / 2;
        LO(0, "menu pointer view %.0fx%.0f -> %.0fx%.0f", w, h, a[1], a[2]);
        return;
    }
    if (cine43_ && scr_w_ && (long)(w + 0.5f) == scr_w_ && h < scr_h_ - 2 && w > ref + 1 && !ui_mode_ &&
        !skip_wipe(h)) {
        a[1] = (float)ref;
        SetRect(&cine_band_, (long)(a[3] - ref / 2), (long)(a[4] - h / 2), (long)(a[3] + ref / 2 + 0.5),
                (long)(a[4] + h / 2 + 0.5));
        if (verbose_) {                 /* (which modules are on the stack: cutscene, or a letterbox wipe?) */
            char ms[160] = "";
            void **sp = (void **)a, **top = (void **)((NT_TIB *)NtCurrentTeb())->StackBase;
            int i;
            if (!nmr_) mods_refresh();
            for (i = 0; i < 256 && sp + i < top; i++) {
                MR *m = mod_of(sp[i]);
                if (m && !strstr(ms, m->name) && strlen(ms) + strlen(m->name) + 2 < sizeof ms) {
                    strcat(ms, m->name);
                    strcat(ms, " ");
                }
            }
            LO(0, "cutscene view %.0fx%.0f at %.0f,%.0f: kept 4:3 (%.0fx%.0f), fov %.1f; stack: %s", w, h,
               a[3], a[4], ref, h, f * 57.29578, ms);
        }
        return;
    }
    if (horplus_ && h > 0 && w > ref + 1 && f > 0.01 && f < 3.0)
        f = 2.0 * atan(tan(f * 0.5) * w / ref);
    LO(0, "view %.0fx%.0f: fov %.1f -> %.1f degrees", w, h, a[0] * 57.29578, f * 57.29578);
    if (dump_on_) L("  dump: view %.0fx%.0f at %.0f,%.0f fov %.1f", w, h, a[3], a[4], a[0] * 57.29578);
    a[0] = (float)f;
}
__declspec(naked) static void cam_stub(void)
{
    __asm {
        push ecx
        lea eax, [esp + 8]              ; the engine's arguments
        push eax
        call cam_args
        pop ecx
        fld dword ptr [esp + 4]         ; (the two instructions the jump replaced)
        fmul dword ptr [cam_half_]
        jmp dword ptr [cam_back_]
    }
}
static void cam_init(void)
{
    DWORD old;
    if (memcmp(CAM_FN, cam_orig_, sizeof cam_orig_)) { L("Hor+: ENGINE.exe not as expected; left off"); return; }
    if (!VirtualProtect(CAM_FN, 10, PAGE_EXECUTE_READWRITE, &old)) return;
    CAM_FN[0] = 0xE9;
    *(DWORD *)(CAM_FN + 1) = (DWORD)((BYTE *)cam_stub - (CAM_FN + 5));
    memset(CAM_FN + 5, 0x90, 5);
    VirtualProtect(CAM_FN, 10, old, &old);
    FlushInstructionCache(GetCurrentProcess(), CAM_FN, 10);
    L("projection hook on (Hor+ %s)", horplus_ ? "on" : "off");
}

/* ---- logo movies -------------------------------------------------------------------------------
   The engine plays resource\worlds\logo1/2.avi through MCI into its window.  MCI draws them with GDI,
   which a full-screen DirectDraw/D3D display (dgVoodoo) never shows, so they came out black.  MCI keeps
   playing them (sound, timing, the end-of-movie message the engine waits for); this decodes the same
   frames itself (AVIFile, the movies' own Video 1 codec) and shows the one MCI is at, at the movie's
   own aspect, centred and scaled to the full height.  sdfix.ini [movies] skip=1 skips them instead. */
typedef MCIERROR (WINAPI *MCI_t)(MCIDEVICEID, UINT, DWORD_PTR, DWORD_PTR);
static MCI_t real_mci_;
static int mv_skip_;
static MCIDEVICEID mv_id_;
static PAVIFILE mv_file_;
static PAVISTREAM mv_st_;
static PGETFRAME mv_gf_;
static LONG mv_first_, mv_n_, mv_shown_ = -1;
static DWORD mv_rate_, mv_scale_, mv_t0_;
static long mv_w_, mv_h_;
static void *mv_surf_;
static unsigned mv_frames_;

static void mv_close(void)
{
    if (mv_on_ || mv_file_) L("movie closed: %u frames shown", mv_frames_);
    mv_on_ = 0;
    mv_id_ = 0;
    if (mv_gf_) AVIStreamGetFrameClose(mv_gf_);
    if (mv_st_) AVIStreamRelease(mv_st_);
    if (mv_file_) AVIFileRelease(mv_file_);
    mv_gf_ = NULL; mv_st_ = NULL; mv_file_ = NULL;
    mv_shown_ = -1;
}
static void mv_open(const char *name)
{
    static int init;
    AVISTREAMINFOA si;
    BITMAPINFOHEADER want;
    static const WORD bpps[] = { 32, 24 };
    HRESULT hr;
    int i;
    mv_close();
    if (!init) { AVIFileInit(); init = 1; }
    hr = AVIFileOpenA(&mv_file_, name, OF_READ | OF_SHARE_DENY_NONE, NULL);
    if (FAILED(hr)) { L("movie %s: AVIFileOpen = %08lx", name, hr); mv_file_ = NULL; return; }
    hr = AVIFileGetStream(mv_file_, &mv_st_, streamtypeVIDEO, 0);
    if (FAILED(hr)) { L("movie %s: no video stream (%08lx)", name, hr); mv_st_ = NULL; mv_close(); return; }
    memset(&si, 0, sizeof si);
    AVIStreamInfoA(mv_st_, &si, sizeof si);
    mv_rate_ = si.dwRate; mv_scale_ = si.dwScale ? si.dwScale : 1;
    mv_w_ = si.rcFrame.right - si.rcFrame.left;
    mv_h_ = si.rcFrame.bottom - si.rcFrame.top;
    mv_first_ = AVIStreamStart(mv_st_);
    mv_n_ = AVIStreamLength(mv_st_);
    for (i = 0; i < 2 && !mv_gf_; i++) {
        memset(&want, 0, sizeof want);
        want.biSize = sizeof want;
        want.biWidth = mv_w_;
        want.biHeight = mv_h_;
        want.biPlanes = 1;
        want.biBitCount = bpps[i];
        want.biCompression = BI_RGB;
        mv_gf_ = AVIStreamGetFrameOpen(mv_st_, &want);
    }
    if (!mv_gf_) mv_gf_ = AVIStreamGetFrameOpen(mv_st_, NULL);
    L("movie %s: %ldx%ld, %ld frames at %lu/%lu fps, decoder %s", name, mv_w_, mv_h_, mv_n_, mv_rate_,
      mv_scale_, mv_gf_ ? "open" : "NOT AVAILABLE");
    if (!mv_gf_ || mv_w_ <= 0 || mv_h_ <= 0) mv_close();
}
static unsigned mask_shift(DWORD m, unsigned *bits)
{
    unsigned s = 0, n = 0;
    if (!m) { *bits = 0; return 0; }
    while (!(m & 1)) { m >>= 1; s++; }
    while (m & 1) { m >>= 1; n++; }
    *bits = n;
    return s;
}
/* One decoded frame (a packed DIB) -> mv_surf_ (made on first use, the display's own pixel format). */
static int mv_upload(BITMAPINFOHEADER *b)
{
    IDirectDrawSurface4 *s;
    DDSURFACEDESC2 d;
    DDPIXELFORMAT pf;
    RGBQUAD *pal;
    BYTE *bits;
    unsigned rs, gs, bs, rn, gn, bn, bpp;
    long x, y, w, h, stride;
    HRESULT hr;
    if (!dd4_) return 0;
    if (!mv_surf_ || mv_w_ != b->biWidth) {
        if (mv_surf_) { ((IUnknown *)mv_surf_)->lpVtbl->Release((IUnknown *)mv_surf_); mv_surf_ = NULL; }
        memset(&d, 0, sizeof d);
        d.dwSize = sizeof d;
        d.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT;
        d.dwWidth = b->biWidth;
        d.dwHeight = labs(b->biHeight);
        d.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN | DDSCAPS_VIDEOMEMORY;
        hr = ((CS_t)ORIG(dd4_, IDX(IDirectDraw4Vtbl, CreateSurface)))(dd4_, (DDSURFACEDESC *)&d, &mv_surf_, NULL);
        L("movie: frame surface %ldx%ld = %08lx", (long)d.dwWidth, (long)d.dwHeight, hr);
        if (FAILED(hr)) { mv_surf_ = NULL; return 0; }
    }
    s = (IDirectDrawSurface4 *)mv_surf_;
    memset(&pf, 0, sizeof pf);
    pf.dwSize = sizeof pf;
    s->lpVtbl->GetPixelFormat(s, &pf);
    rs = mask_shift(pf.dwRBitMask, &rn);
    gs = mask_shift(pf.dwGBitMask, &gn);
    bs = mask_shift(pf.dwBBitMask, &bn);
    bpp = b->biBitCount;
    w = b->biWidth;
    h = labs(b->biHeight);
    pal = (RGBQUAD *)((BYTE *)b + b->biSize);
    bits = (BYTE *)pal;
    if (bpp <= 8) bits += (b->biClrUsed ? b->biClrUsed : (1u << bpp)) * sizeof(RGBQUAD);
    else if (b->biCompression == BI_BITFIELDS) bits += 3 * sizeof(DWORD);
    stride = ((w * bpp + 31) / 32) * 4;
    memset(&d, 0, sizeof d);
    d.dwSize = sizeof d;
    hr = s->lpVtbl->Lock(s, NULL, &d, DDLOCK_WAIT | DDLOCK_WRITEONLY, NULL);
    if (FAILED(hr)) { LO(1, "movie: Lock = %08lx", hr); return 0; }
    for (y = 0; y < h; y++) {
        BYTE *src = bits + (b->biHeight > 0 ? h - 1 - y : y) * stride;
        BYTE *dst = (BYTE *)d.lpSurface + y * d.lPitch;
        for (x = 0; x < w; x++) {
            unsigned r, g, bl;
            DWORD px;
            switch (bpp) {
            case 8:  r = pal[src[x]].rgbRed; g = pal[src[x]].rgbGreen; bl = pal[src[x]].rgbBlue; break;
            case 16: { WORD v = ((WORD *)src)[x];              /* (BI_RGB 16-bit is 5:5:5) */
                       r = (v >> 7) & 0xF8; g = (v >> 2) & 0xF8; bl = (v << 3) & 0xF8; } break;
            case 24: bl = src[x * 3]; g = src[x * 3 + 1]; r = src[x * 3 + 2]; break;
            default: bl = src[x * 4]; g = src[x * 4 + 1]; r = src[x * 4 + 2]; break;
            }
            px = ((r >> (8 - rn)) << rs) | ((g >> (8 - gn)) << gs) | ((bl >> (8 - bn)) << bs);
            switch (d.ddpfPixelFormat.dwRGBBitCount) {
            case 16: ((WORD *)dst)[x] = (WORD)px; break;
            case 24: dst[x * 3] = (BYTE)px; dst[x * 3 + 1] = (BYTE)(px >> 8); dst[x * 3 + 2] = (BYTE)(px >> 16); break;
            default: ((DWORD *)dst)[x] = px; break;
            }
        }
    }
    s->lpVtbl->Unlock(s, NULL);
    return 1;
}
/* The frame MCI is at, drawn into the back buffer (black around it).  Returns 1 if drawn. */
static int mv_paint(void *primary)
{
    IDirectDrawSurface4 *p = (IDirectDrawSurface4 *)primary, *back = NULL;
    DDSCAPS2 caps;
    DDBLTFX fx;
    RECT rd;
    Blt_t blt;
    long w;
    if (!mv_surf_ || mv_shown_ < 0 || !scr_h_) return 0;
    memset(&caps, 0, sizeof caps);
    caps.dwCaps = DDSCAPS_BACKBUFFER;
    if (FAILED(p->lpVtbl->GetAttachedSurface(p, &caps, &back)) || !back) return 0;
    blt = (Blt_t)ORIG(back, IDX(IDirectDrawSurface4Vtbl, Blt));
    memset(&fx, 0, sizeof fx);
    fx.dwSize = sizeof fx;
    blt(back, NULL, NULL, NULL, DDBLT_COLORFILL | DDBLT_WAIT, &fx);
    w = scr_h_ * mv_w_ / mv_h_;
    if (w > scr_w_) w = scr_w_;
    SetRect(&rd, (scr_w_ - w) / 2, 0, (scr_w_ - w) / 2 + w, scr_h_);
    LO(0, "movie frame drawn to (%ld,%ld-%ld,%ld) = %08lx", rd.left, rd.top, rd.right, rd.bottom,
       blt(back, &rd, mv_surf_, NULL, DDBLT_WAIT, NULL));
    back->lpVtbl->Release(back);
    return 1;
}
static LONG mv_pos(void)                /* the frame MCI is showing */
{
    MCI_STATUS_PARMS sp;
    memset(&sp, 0, sizeof sp);
    sp.dwItem = MCI_STATUS_POSITION;
    if (real_mci_(mv_id_, MCI_STATUS, MCI_STATUS_ITEM, (DWORD_PTR)&sp) == 0)
        return (LONG)sp.dwReturn;
    return (LONG)((unsigned __int64)(GetTickCount() - mv_t0_) * mv_rate_ / (1000ull * mv_scale_));
}
static void mv_tick(void)               /* (from the engine's message loop while a movie plays) */
{
    LONG f;
    BITMAPINFOHEADER *b;
    if (!mv_on_ || !prim_ || mv_in_) return;
    f = mv_pos();
    if (f < mv_first_) f = mv_first_;
    if (f >= mv_first_ + mv_n_) f = mv_first_ + mv_n_ - 1;
    if (f == mv_shown_) return;
    b = (BITMAPINFOHEADER *)AVIStreamGetFrame(mv_gf_, f);
    if (!b || !mv_upload(b)) { LO(1, "movie: frame %ld not decoded", f); return; }
    mv_shown_ = f;
    mv_in_ = 1;
    if (mv_paint(prim_)) {
        HRESULT hr = ((Flip_t)ORIG(prim_, IDX(IDirectDrawSurface4Vtbl, Flip)))(prim_, NULL, DDFLIP_WAIT);
        if (FAILED(hr)) LO(1, "movie: Flip = %08lx", hr);
        mv_frames_++;
    }
    mv_in_ = 0;
}
static MCIERROR WINAPI my_mci(MCIDEVICEID id, UINT msg, DWORD_PTR fl, DWORD_PTR prm)
{
    MCIERROR r;
    if (msg == MCI_PLAY && id && id == mv_id_ && mv_skip_ && (fl & MCI_NOTIFY) && prm) {
        HWND w = (HWND)((MCI_PLAY_PARMS *)prm)->dwCallback;
        L("movie skipped (sdfix.ini [movies] skip=1)");
        PostMessageA(w, MM_MCINOTIFY, MCI_NOTIFY_SUCCESSFUL, id);
        return 0;
    }
    r = real_mci_(id, msg, fl, prm);
    if (msg == MCI_OPEN && !r && prm && (fl & MCI_OPEN_ELEMENT)) {
        MCI_OPEN_PARMSA *op = (MCI_OPEN_PARMSA *)prm;
        L("MCI open \"%s\" (%s) = device %u", op->lpstrElementName ? op->lpstrElementName : "?",
          (fl & MCI_OPEN_TYPE) && op->lpstrDeviceType ? op->lpstrDeviceType : "-", op->wDeviceID);
        if (op->lpstrElementName && strstr(_strupr(strcpy((char *)_alloca(strlen(op->lpstrElementName) + 1),
                                                          op->lpstrElementName)), ".AVI")) {
            mv_open(op->lpstrElementName);
            mv_id_ = mv_file_ ? op->wDeviceID : 0;
            mv_frames_ = 0;
        }
    }
    else if (id && id == mv_id_) {
        if (msg == MCI_PLAY) { mv_on_ = !r; mv_t0_ = GetTickCount(); L("MCI play fl %08lx = %lu", (DWORD)fl, r); }
        else if (msg == MCI_STOP) mv_on_ = 0;
        else if (msg == MCI_CLOSE) mv_close();
    }
    else if (msg != MCI_STATUS)
        LO(r != 0, "MCI %04x dev %u fl %08lx = %lu", msg, id, (DWORD)fl, r);
    return r;
}

/* ---- start-up ---------------------------------------------------------------------------------- */
static int CALLBACK font_cb(const LOGFONTA *lf, const TEXTMETRICA *tm, DWORD ty, LPARAM p)
{
    *(int *)p = 1;
    return 0;
}
static void load_fonts(void)
{
    char pat[MAX_PATH], path[MAX_PATH];
    WIN32_FIND_DATAA fd;
    HANDLE h;
    static const char *const want[] = { "log-russ", "log-russ-Italic", "seawolf" };
    int i, found;
    HDC dc;
    sprintf(pat, "%ssdfix\\fonts\\*.ttf", dir_);
    h = FindFirstFileA(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            sprintf(path, "%ssdfix\\fonts\\%s", dir_, fd.cFileName);
            L("font %s: %d face(s)", fd.cFileName, AddFontResourceExA(path, FR_PRIVATE, 0));
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    dc = GetDC(NULL);
    for (i = 0; i < 3; i++) {
        LOGFONTA lf;
        memset(&lf, 0, sizeof lf);
        lf.lfCharSet = DEFAULT_CHARSET;
        strcpy(lf.lfFaceName, want[i]);
        found = 0;
        EnumFontFamiliesExA(dc, &lf, (FONTENUMPROCA)font_cb, (LPARAM)&found, 0);
        L("face \"%s\" %s", want[i], found ? "available" : "MISSING");
    }
    ReleaseDC(NULL, dc);
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD why, void *res)
{
    if (why == DLL_PROCESS_ATTACH) {
        char path[MAX_PATH], *p, ini[MAX_PATH], chain[MAX_PATH];
        DisableThreadLibraryCalls(inst);
        InitializeCriticalSection(&cs_);
        GetModuleFileNameA(NULL, dir_, MAX_PATH);
        p = strrchr(dir_, '\\');
        if (p) p[1] = 0;
        sprintf(path, "%ssdfix.log", dir_);
        logf_ = fopen(path, "w");
        sprintf(ini, "%ssdfix.ini", dir_);
        verbose_ = GetPrivateProfileIntA("debug", "log", 0, ini);
        if (GetPrivateProfileIntA("compat", "dpiaware", 1, ini)) {
            /* (what the HighDpiAware compatibility setting did: without it Windows scales the game's
               full-screen window on a scaled desktop and the picture comes out wrong) */
            BOOL (WINAPI *sda)(void) = (BOOL (WINAPI *)(void))GetProcAddress(GetModuleHandleA("user32.dll"),
                                                                         "SetProcessDPIAware");
            dpi_ok_ = sda ? sda() : 0;
        }
        GetPrivateProfileStringA("chain", "ddraw", "", chain, MAX_PATH, ini);
        if (chain[0] && !strchr(chain, ':')) {
            sprintf(path, "%s%s", dir_, chain);
            strcpy(chain, path);
        }
        if (!chain[0]) {
            GetSystemDirectoryA(chain, MAX_PATH);
            strcat(chain, "\\ddraw.dll");
        }
        real_ = LoadLibraryA(chain);
        L("sdfix 1.0; DPI aware %s; real ddraw: %s (%s)", dpi_ok_ ? "yes" : "no", chain, real_ ? "loaded" : "NOT LOADED");
        pass_init();
        load_fonts();
        real_mba_ = (MBA_t)iat_hook("USER32.dll", "MessageBoxA", my_MessageBoxA);
        real_cci_ = (CCI_t)iat_hook("ole32.dll", "CoCreateInstance", my_CoCreateInstance);
        real_scp_ = (SCP_t)iat_hook("USER32.dll", "SetCursorPos", my_SetCursorPos);
        real_cc_ = (CC_t)iat_hook("USER32.dll", "ClipCursor", my_ClipCursor);
        real_pm_ = (PM_t)iat_hook("USER32.dll", "PeekMessageA", my_PeekMessageA);
        real_mci_ = (MCI_t)iat_hook("WINMM.dll", "mciSendCommandA", my_mci);
        mv_skip_ = GetPrivateProfileIntA("movies", "skip", 0, ini);
        trace_ = GetPrivateProfileIntA("debug", "trace", 0, ini);
        snd_dbg_ = GetPrivateProfileIntA("debug", "sound", 0, ini);
        snd_fix_ = GetPrivateProfileIntA("sound", "cues", 1, ini);
        if (snd_dbg_ || snd_fix_) snd_init();
        horplus_ = GetPrivateProfileIntA("view", "horplus", 1, ini);
        spyfix_ = GetPrivateProfileIntA("view", "spyglass", 1, ini);
        fade_fix_ = GetPrivateProfileIntA("view", "fades", 1, ini);
        travel_bars_ = GetPrivateProfileIntA("view", "travelbars", 0, ini);
        {
            char cs[16];
            GetPrivateProfileStringA("view", "cutscenes", "4:3", cs, sizeof cs, ini);
            cine43_ = _stricmp(cs, "wide") != 0;
        }
        cam_init();
        ui_vw_ = GetPrivateProfileIntA("ui", "width", 1440, ini);     /* (0: the 2D screens as they were) */
        ui_vh_ = GetPrivateProfileIntA("ui", "height", 1080, ini);
        if (ui_vw_ <= 0 || ui_vh_ <= 0) ui_vw_ = ui_vh_ = 0;
        ui_init();
    }
    else if (why == DLL_PROCESS_DETACH && logf_) {
        L("exit: %u flips, %u scenes", frame_, scenes_);
        fclose(logf_);
        logf_ = NULL;
    }
    return TRUE;
}
