@echo off
rem sdfix: builds proxy\ddraw.dll (32-bit) with MSVC Build Tools 2022.
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars32.bat" >nul || exit /b 1
if not exist obj mkdir obj
cl /nologo /c /O2 /W3 /MT /D_CRT_SECURE_NO_WARNINGS /Foobj\ sdfix.c || exit /b 1
link /nologo /DLL /DEF:ddraw.def /OUT:ddraw.dll obj\sdfix.obj user32.lib gdi32.lib || exit /b 1
echo Built: proxy\ddraw.dll
