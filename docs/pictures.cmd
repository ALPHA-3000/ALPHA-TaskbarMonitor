@echo off
rem Draws the pictures of the README again. Needs a finished build.cmd.
setlocal
cd /d "%~dp0..\build" || exit /b 1
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
set "PATH=%PATH%;%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
cl /nologo /O2 /MT /W4 /EHsc /std:c++20 /utf-8 /DUNICODE /D_UNICODE ..\docs\Pictures.cpp App.res /Fe:Pictures.exe /link /MANIFEST:NO user32.lib gdi32.lib shell32.lib ole32.lib advapi32.lib dwmapi.lib pdh.lib iphlpapi.lib version.lib windowsapp.lib || exit /b 1
.\Pictures.exe || exit /b 1
pwsh -NoProfile -Command "Add-Type -AssemblyName PresentationCore; foreach ($n in 'dark-celsius', 'dark-fahrenheit', 'light-celsius', 'light-fahrenheit', 'warning-celsius', 'warning-fahrenheit', 'charts-dark', 'charts-light') { $in = [IO.File]::OpenRead(\"$PWD\$n.bmp\"); $f = [Windows.Media.Imaging.BitmapFrame]::Create($in); $e = [Windows.Media.Imaging.PngBitmapEncoder]::new(); $e.Frames.Add([Windows.Media.Imaging.BitmapFrame]::Create([Windows.Media.Imaging.FormatConvertedBitmap]::new($f, [Windows.Media.PixelFormats]::Bgr24, $null, 0))); $o = [IO.File]::Create((Resolve-Path ..\docs).Path + \"\$n.png\"); $e.Save($o); $o.Dispose(); $in.Dispose() }"
