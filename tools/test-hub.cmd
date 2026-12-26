@echo off
setlocal
cd /d "%~dp0.."
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSPATH=%%i"
call "%VSPATH%\VC\Auxiliary\Build\vcvars64.bat" >nul
if not exist build mkdir build
call src\BakeFonts.cmd "build\Fonts.res"
if errorlevel 1 exit /b 1
rem Inert marker for module recognition tests. No plugin code or entry point.
link /nologo /DLL /NOENTRY /MACHINE:X64 /NODEFAULTLIB /OUT:build\WorldDiffTestMarker.bin build\Fonts.res
if errorlevel 1 exit /b 1
cl /nologo /std:c++latest /D WIN32_LEAN_AND_MEAN /Isrc /DIMGUI_USER_CONFIG=\"ImGuiConfig.h\" /utf-8 /W4 /WX /EHsc /O2 /MT /Ithird_party\imgui /Itools  tools\test_hub.cpp src\NativeInput.cpp src\State.cpp src\Profiles.cpp src\ModelCatalog.cpp src\Transform.cpp src\TransformSlots.cpp src\PlayerState.cpp src\Multiplayer.cpp third_party\imgui\imgui.cpp third_party\imgui\imgui_draw.cpp third_party\imgui\imgui_widgets.cpp third_party\imgui\imgui_tables.cpp third_party\imgui\imgui_impl_dx11.cpp third_party\imgui\imgui_impl_win32.cpp build\FontCodec.obj build\Fonts.res /Fo:build\ /Fe:build\test_hub.exe /link d3d11.lib dxgi.lib dwmapi.lib user32.lib gdi32.lib imm32.lib ole32.lib
exit /b %errorlevel%
