@echo off
setlocal
cd /d "%~dp0.."
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSPATH=%%i"
call "%VSPATH%\VC\Auxiliary\Build\vcvars64.bat" >nul
if not exist build mkdir build
call src\BakeFonts.cmd "build\Fonts.res"
if errorlevel 1 exit /b 1
cl /nologo /std:c++latest /utf-8 /W4 /WX /EHsc /O2 /MT /Ithird_party\imgui /Isrc /DIMGUI_USER_CONFIG=\"ImGuiConfig.h\" tools\test_fonts.cpp third_party\imgui\imgui.cpp third_party\imgui\imgui_draw.cpp third_party\imgui\imgui_widgets.cpp third_party\imgui\imgui_tables.cpp build\FontCodec.obj build\Fonts.res /Fo:build\ /Fe:build\test_fonts.exe /link user32.lib gdi32.lib
exit /b %errorlevel%
