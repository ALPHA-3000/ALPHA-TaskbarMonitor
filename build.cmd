@echo off
rem Builds build\ALPHA-TaskbarMonitor.exe and runs the tests. Needs Visual Studio or its free Build Tools, with C++.
setlocal
cd /d "%~dp0"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS echo Visual Studio with C++ was not found.& exit /b 1
set "PATH=%PATH%;%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
if not exist build mkdir build
cd build
set FLAGS=/nologo /O2 /MT /W4 /EHsc /std:c++20 /utf-8 /DUNICODE /D_UNICODE
set LIBS=user32.lib gdi32.lib shell32.lib ole32.lib advapi32.lib dwmapi.lib pdh.lib iphlpapi.lib version.lib windowsapp.lib
rc /nologo /i ..\res /fo App.res ..\res\App.rc || exit /b 1
cl %FLAGS% ..\src\Main.cpp App.res /Fe:ALPHA-TaskbarMonitor.exe /link /SUBSYSTEM:WINDOWS /MANIFEST:NO %LIBS% || exit /b 1
cl %FLAGS% ..\test\Test.cpp App.res /Fe:Test.exe /link /MANIFEST:NO %LIBS% || exit /b 1
.\Test.exe