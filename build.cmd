@echo off
setlocal
cd /d "%~dp0"
if not defined VSCMD_ARG_TGT_ARCH (
    for /f "usebackq tokens=*" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%V\VC\Auxiliary\Build\vcvars64.bat" >nul
)
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x64" (
    echo Open an x64 Native Tools Command Prompt for Visual Studio with a Windows SDK.
    exit /b 1
)
if not exist build mkdir build
rc.exe /nologo /fo build\drift.res drift.rc || exit /b 1
set "CFLAGS=/nologo /W4 /WX /utf-8 /std:c11 /O1 /MT /Gy /Gw /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0A00 /guard:cf /Fo:build\"
rem Use the Windows Universal CRT with static VC runtime support.
set "FLAGS=/link /NODEFAULTLIB:libucrt.lib ucrt.lib /Brepro /OPT:REF /OPT:ICF /DYNAMICBASE /NXCOMPAT /HIGHENTROPYVA /guard:cf /MANIFEST:EMBED /MANIFESTINPUT:drift.manifest"
set "LIBS=kernel32.lib user32.lib shell32.lib gdi32.lib dwmapi.lib advapi32.lib comctl32.lib"
cl.exe %CFLAGS% drift.c panel.c options.c player.c startup.c settings.c build\drift.res %LIBS% winmm.lib delayimp.lib /Fe:build\Drift.exe %FLAGS% /SUBSYSTEM:WINDOWS /DELAYLOAD:WINMM.dll /DELAYLOAD:COMCTL32.dll /DELAYLOAD:dwmapi.dll || exit /b 1
if /i not "%~1"=="test" exit /b 0
cl.exe %CFLAGS% sound_test.c /Fe:build\sound_test.exe /link /NODEFAULTLIB:libucrt.lib ucrt.lib || exit /b 1
build\sound_test.exe || exit /b 1
cl.exe %CFLAGS% mix_test.c /Fe:build\mix_test.exe /link /NODEFAULTLIB:libucrt.lib ucrt.lib || exit /b 1
build\mix_test.exe || exit /b 1
cl.exe %CFLAGS% /DQUIET_TEST settings.c settings_test.c /Fe:build\settings_test.exe /link /NODEFAULTLIB:libucrt.lib ucrt.lib || exit /b 1
build\settings_test.exe || exit /b 1
cl.exe %CFLAGS% device_test.c user32.lib /Fe:build\device_test.exe /link /NODEFAULTLIB:winmm.lib /NODEFAULTLIB:libucrt.lib ucrt.lib || exit /b 1
build\device_test.exe || exit /b 1
cl.exe %CFLAGS% /DQUIET_TEST startup.c startup_test.c advapi32.lib /Fe:build\startup_test.exe || exit /b 1
build\startup_test.exe || exit /b 1
cl.exe %CFLAGS% /DQUIET_TEST drift.c panel.c options.c player.c startup.c settings.c build\drift.res %LIBS% psapi.lib /Fe:build\ui_test.exe %FLAGS% /SUBSYSTEM:CONSOLE || exit /b 1
build\ui_test.exe || exit /b 1
