@echo off
setlocal
if "%~1"=="" exit /b 1
set "OUT=%~dp1"
rem Function-level linking keeps the encoder out of the plugin.
cl /nologo /TC /utf-8 /MT /O2 /Gy /Gw /W3 /c third_party\zstd\zstd.c /Fo:"%OUT%FontCodec.obj"
if errorlevel 1 exit /b 1
cl /nologo /std:c++20 /utf-8 /MT /O2 /W4 /WX /EHsc src\PackFonts.cpp "%OUT%FontCodec.obj" /Fo:"%OUT%PackFonts.obj" /Fe:"%OUT%PackFonts.exe" /link /OPT:REF
if errorlevel 1 exit /b 1
"%OUT%PackFonts.exe" "%OUT%NotoSansSC.zst"
if errorlevel 1 exit /b 1
rc /nologo /i "%OUT%." /fo "%~f1" src\Fonts.rc
exit /b %errorlevel%
