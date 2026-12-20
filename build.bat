@echo off
setlocal
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
    echo [ERROR] vswhere.exe not found. Please install Visual Studio Build Tools.
    exit /b 1
)
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
    set "VSINSTALL=%%i"
)
if "%VSINSTALL%"=="" (
    echo [ERROR] Visual Studio C++ toolchain not found.
    exit /b 1
)
call "%VSINSTALL%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 (
    echo [ERROR] Failed to initialize MSVC x64 environment.
    exit /b 1
)

cd /d "%~dp0"
if not exist build mkdir build

echo Compiling resources (A6 icon)...
rc /nologo /fo build\app.res src\app.rc
if errorlevel 1 (
    echo [FAILED] Resource compile error.
    exit /b 1
)

echo Compiling AudacityLauncher.exe (C++20 / Direct2D / WIC / WinHTTP)...
cl /nologo /utf-8 /std:c++20 /O2 /MT /EHsc /W3 /Brepro /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN ^
    src\main.cpp ^
    build\app.res ^
    /Fo:build\ ^
    /Fe:AudacityLauncher.exe ^
    /link /SUBSYSTEM:WINDOWS /PDBALTPATH:AudacityLauncher.pdb ^
    d2d1.lib dwrite.lib dwmapi.lib windowscodecs.lib winhttp.lib ole32.lib shell32.lib user32.lib gdi32.lib advapi32.lib comdlg32.lib bcrypt.lib

if errorlevel 1 (
    echo [FAILED] Build error.
    exit /b 1
)
echo [OK] Built AudacityLauncher.exe
endlocal
