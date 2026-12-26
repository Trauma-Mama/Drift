@echo off
setlocal
rem Example from v1.3 source: compare\compare-runtime.cmd ..\v1.2 . /O1
if "%~2"=="" exit /b 2
set "old=%~f1"
set "new=%~f2"
set "out=%~dp0..\build\compare"
if not "%~4"=="" set "out=%~f4"
set "opt=/O1"
if /i "%~3"=="/O2" set "opt=/O2"
if not exist "%out%" mkdir "%out%"
cd /d "%out%" || exit /b 2
if not defined VSCMD_ARG_TGT_ARCH (
    for /f "usebackq tokens=*" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%V\VC\Auxiliary\Build\vcvars64.bat" >nul
)
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x64" exit /b 2
set "flags=/nologo /W4 /WX /utf-8 /std:c11 /MT /Gy /Gw /guard:cf"
set "libs=/link /NODEFAULTLIB:libucrt.lib ucrt.lib /OPT:REF /OPT:ICF /guard:cf"
echo Comparing v1.2 /O1 against v1.3 Classic %opt%, both with Windows UCRT.
cl %flags% /O1 /I"%old%" /DREF_BUILD /DWRITE_REFERENCE "%~dp0render.c" "%~dp0main.c" /Fe:reference.exe %libs% || exit /b 2
cl %flags% %opt% /I"%new%" /DREAD_REFERENCE "%~dp0render.c" "%~dp0main.c" /Fe:candidate.exe %libs% || exit /b 2
rem Binary PCM stays in a pipe. No audio output or recordings.
reference.exe | candidate.exe
exit /b %ERRORLEVEL%
