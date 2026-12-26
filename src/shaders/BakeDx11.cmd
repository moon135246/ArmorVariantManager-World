@echo off
setlocal
if "%~1"=="" exit /b 1
cl /nologo /std:c++latest /utf-8 /MT /W4 /WX /EHsc /D WIN32_LEAN_AND_MEAN /D NOMINMAX src\shaders\BakeDx11.cpp /Fo:"%~f1\BakeDx11.obj" /Fe:"%~f1\BakeDx11.exe" /link d3dcompiler.lib
if errorlevel 1 exit /b 1
"%~f1\BakeDx11.exe" "%~f1\Dx11Programs.inc"
exit /b %errorlevel%
