@echo off
setlocal
rem Example from v1.3 source: compare\benchmark.cmd ..\v1.2 . 4
if "%~2"=="" exit /b 2
set "old=%~f1"
set "new=%~f2"
set "out=%~dp0..\build\compare"
if not "%~4"=="" set "out=%~f4"
set "affinity="
if not "%~3"=="" set "affinity=/DBENCH_CPU=%~3"
if not exist "%out%" mkdir "%out%"
cd /d "%out%" || exit /b 2
if not defined VSCMD_ARG_TGT_ARCH (
    for /f "usebackq tokens=*" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%V\VC\Auxiliary\Build\vcvars64.bat" >nul
)
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x64" exit /b 2
set "flags=/nologo /W4 /WX /utf-8 /std:c11 /MT /O1 /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0A00 /Gy /Gw /guard:cf"
set "libs=/link /NODEFAULTLIB:libucrt.lib ucrt.lib /OPT:REF /OPT:ICF /guard:cf"
cl %flags% %affinity% /I"%old%" /DBENCH_V12 "%new%\benchmark.c" /Fe:bench-v12.exe %libs% || exit /b 2
cl %flags% %affinity% "%new%\benchmark.c" /Fe:bench-v13.exe %libs% || exit /b 2
echo v1.2 reference
bench-v12.exe || exit /b 1
echo v1.3 candidate
bench-v13.exe || exit /b 1
