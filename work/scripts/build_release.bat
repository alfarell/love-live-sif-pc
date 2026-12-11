@echo off
rem Builds the release build into work\build\release (configure it first as in repository\docs\BUILD.md).
rem Finds Visual Studio with vswhere and runs from the repository folder next to this script, so it works on any PC.
setlocal EnableDelayedExpansion
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Llvm.Clang -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR (echo Visual Studio not found & exit /b 1)
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
rem keep w64devkit (if installed) off PATH so CMake does not pick its gcc tools
set "W64=%LOCALAPPDATA%\w64devkit\bin"
set "PATH=!PATH:%W64%;=!"
set "PATH=!PATH:;%W64%=!"
cd /d "%~dp0..\..\repository"
cmake --build ..\work\build\release --target sif sif_video_test || exit /b 1
echo BUILD OK
