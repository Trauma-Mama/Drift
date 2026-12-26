/* Compile only with QUIET_TEST. Never use the real startup key or WinMM.
   The hidden controls paint to a bitmap. No input is sent to the desktop. */
#ifndef QUIET_TEST
#error This file can only be used with the silent test backend
#endif
#include <stdio.h>
#include <limits.h>
#include <psapi.h>
#include <string.h>

#include "test.h"

static void memory(const char *label)
{
    PROCESS_MEMORY_COUNTERS_EX2 stat = {0};
    stat.cb = sizeof(stat);
    if (GetProcessMemoryInfo(GetCurrentProcess(),(PROCESS_MEMORY_COUNTERS *)&stat,sizeof(stat)))
        printf("%s: %zu KiB private resident, %zu KiB private commit, %zu KiB total resident\n",
          label,stat.PrivateWorkingSetSize/1024,stat.PrivateUsage/1024,stat.WorkingSetSize/1024);
}

static ULONGLONG process_time(void)
{
    FILETIME birth, end, kernel, user;
    if (!GetProcessTimes(GetCurrentProcess(),&birth,&end,&kernel,&user)) return 0;
    return (((ULONGLONG)kernel.dwHighDateTime + user.dwHighDateTime) << 32)
           + kernel.dwLowDateTime + (ULONGLONG)user.dwLowDateTime;
}

static void pump(void)
{
    MSG msg;
    while (PeekMessageW(&msg,NULL,0,0,PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

BOOL settled(void)
{
    ULONGLONG end = GetTickCount64()+2000;
    while (player_busy() && GetTickCount64()<end) {
        pump();
        if (player_busy()) MsgWaitForMultipleObjects(0,NULL,FALSE,10,QS_ALLINPUT);
    }
    return !player_busy() && !playing;
}

static BOOL timers(void)
{
    CHECK(next_tick(3600000,FALSE)==3600000 && next_tick(1105,TRUE)==105);
    command(START);
    CHECK(playing && !deadline);
    for (int t=1;t<=3;++t) {
        for (int f=0;f<=4;++f) {
            fade_choice = f;
            command(TIMERS+t);
            CHECK(fade_ms==(ULONGLONG)fades[f]*1000);
            CHECK(remaining()<=(ULONGLONG)minutes[t]*60000);
            CHECK(remaining()>(ULONGLONG)minutes[t]*60000-5000);
            ULONGLONG saved=deadline;
            command(ZERO);
            load_profile(0);
            CHECK(playing && !mix.level && deadline==saved && fade_ms==(ULONGLONG)fades[f]*1000);
            command(ZERO);
            CHECK(mix.level>0 && mix.level<=4);
            deadline=GetTickCount64()+fade_ms/2;
            timer_tick();
            CHECK(playing);
        }
    }
    deadline=GetTickCount64()-1;
    SendMessageW(host,WM_TIMER,CLOCK_ID,0);
    CHECK(settled() && !deadline);
    command(TIMERS);
    return TRUE;
}

static BOOL stress(void)
{
    DWORD start_handles=0, end_handles=0;
    ULONGLONG began=GetTickCount64();
    CHECK(GetProcessHandleCount(GetCurrentProcess(),&start_handles));
    DWORD gdi = GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
    DWORD users = GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS);
    for (int i=0;i<1000;++i) {
        command(OPEN);
        command(SOUNDS+i%SOUND_COUNT);
        if (i%2) visit(MENU);
        SendMessageW(panel,WM_CLOSE,0,0);
        HMENU menu=tray_menu();
        CHECK(menu);
        DestroyMenu(menu);
        if (!(i%20)) pump();
        if ((i+1)%100==0) {
            CHECK(GetProcessHandleCount(GetCurrentProcess(),&end_handles));
            printf("%d cycles, %lu handles, %lu GDI, %lu USER\n",i+1,end_handles,
                   GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS),
                   GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS));
            fflush(stdout);
        }
    }
    CHECK(GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS)<=gdi+1);
    CHECK(GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS)<=users+1);
    memory("After 1000 panel cycles");
    printf("1000 panel cycles in %llu ms\n",GetTickCount64()-began);
    unsigned seed=0x5eaf0001u;
    printf("Random controls seed %08x\n",seed);
    /* Skip only shell repaints during the high-frequency control burst. */
    BOOL registered=in_tray;
    in_tray=FALSE;
    command(START);
    CHECK(playing);
    began=GetTickCount64();
    for (int i=0;i<100000;++i) {
        seed=seed*1664525u+1013904223u;
        int v=(int)(seed>>16)%300-50;
        switch (i%10) {
        case 0: load_profile(seed%SLOTS); break;
        case 1: set_slider(LIMIT,v); break;
        case 2: set_slider(VOLUME,v); break;
        case 3: set_slider(TONE,v); break;
        case 4: set_slider(TONE2,v); break;
        case 5: set_slider(BALANCE,v); break;
        case 6: set_slider(TRIM,v); break;
        case 7: command(SOUNDS+seed%SOUND_COUNT); break;
        case 8: command(ZERO); break;
        case 9: command(seed&0x100 ? LOUDER : SOFTER); break;
        }
        CHECK(mix.level>=0 && mix.level<=prefs.ceiling && prefs.ceiling<=200);
        CHECK(mix.tone>=0 && mix.tone<=100 && mix.tone2>=0 && mix.tone2<=100);
        CHECK(mix.balance>=0 && mix.balance<=100 && playing);
        if (!(i%1000)) pump();
    }
    printf("Control burst in %llu ms\n",GetTickCount64()-began);
    command(STOP);
    CHECK(settled());
    in_tray=registered;
    CHECK(GetProcessHandleCount(GetCurrentProcess(),&end_handles));
    printf("Handles on receiving asynchronous stop: %lu\n",end_handles);
    /* The worker posts completion before Windows finishes thread teardown.
       Compare idle states, after deferred saves and message delivery. */
    save_preferences();
    pump();
    Sleep(300);
    CHECK(GetProcessHandleCount(GetCurrentProcess(),&end_handles));
    printf("100000 controls including 10000 profile loads. Handles %lu -> %lu\n",start_handles,end_handles);
    CHECK(end_handles<=start_handles+2);
    return TRUE;
}

static BOOL app_checks(BOOL full)
{
    CHECK(in_tray && icons[0] && icons[1] && !playing && !panel && mix.level==4);
    CHECK(prefs.ceiling==40 && mix.sensitive && prefs.favorite==-1);
    CHECK(startup_enabled());
    memory("Tray only");
    CHECK(Shell_NotifyIconW(NIM_DELETE,&tray));
    SendMessageW(host,taskbar_created,0,0);
    CHECK(in_tray);
    HMENU menu=tray_menu();
    CHECK(menu && (GetMenuState(menu,DISABLE_START,MF_BYCOMMAND)&MF_CHECKED));
    HMENU choices=GetSubMenu(menu,8);
    CHECK(choices && GetMenuItemCount(choices)==SOUND_COUNT);
    DestroyMenu(menu);
    command(DISABLE_START);
    CHECK(!startup_enabled());
    command(ENABLE_START);
    CHECK(startup_enabled());
    command(SOFTER);
    CHECK(mix.level==2 && !playing);
    command(LOUDER);
    CHECK(mix.level==4);
    command(START);
    Sleep(500);
    CHECK(playing && !panel && !deadline);
    memory("Tray with silent DSP");
    SendMessageW(host,TRAY_EVENT,0,WM_MBUTTONUP);
    CHECK(settled() && !panel);
    SendMessageW(host,TRAY_EVENT,0,NIN_SELECT);
    CHECK(panel && !playing);
    memory("Initial controls");
    CHECK(panel_checks());
    visit(MINI);
    memory("Minimal controls");
    visit(MAIN);
    CHECK(options_checks());
    memory("Full controls after all pages");
    change_shortcut(KEY_STOP,'X');
    change_shortcut(KEY_FAVORITE,'X');
    CHECK(!prefs.keys[KEY_FAVORITE] && notice);
    change_shortcut(KEY_STOP,'Q');
    CHECK(prefs.keys[KEY_STOP]=='X' && notice);
    change_shortcut(KEY_FAVORITE,'R');
    save_preferences();
    Settings again;
    CHECK(settings_read(&again) && again.favorite==4 && again.keys[KEY_STOP]=='X');
    SendMessageW(panel,WM_SYSCOMMAND,SC_MINIMIZE,0);
    CHECK(!panel);
    SendMessageW(host,WM_HOTKEY,KEY_FAVORITE,MAKELPARAM(0,'R'));
    CHECK(playing && !panel);
    for (int i=0; i<3; ++i) SendMessageW(host,WM_HOTKEY,KEY_STOP,MAKELPARAM(0,'X'));
    CHECK(settled());
    CHECK(timers());
    command(OPEN);
    command(START);
    MSG key = {0};
    key.hwnd=GetDlgItem(panel,TOGGLE);
    key.message=WM_KEYDOWN;
    key.wParam=VK_ESCAPE;
    CHECK(panel_key(&key) && settled() && panel);
    CHECK(panel_key(&key) && !panel);
    command(START);
    SendMessageW(host,WM_POWERBROADCAST,PBT_APMSUSPEND,0);
    SendMessageW(host,WM_POWERBROADCAST,PBT_APMRESUMEAUTOMATIC,0);
    CHECK(settled());
    if (full) CHECK(stress());
    command(START);
    command(QUIT);
    CHECK(settled() && !IsWindow(host) && !panel);
    return TRUE;
}

static BOOL timing(BOOL soak)
{
    CHECK(in_tray && !playing && !panel);
    Sleep(1000);
    memory("Timing, idle");
    ULONGLONG before=process_time(), start=GetTickCount64();
    command(START);
    DWORD steps=soak ? 480 : 8;
    for (DWORD i=0;i<steps;++i) {
        int p=(int)(i%SOUND_COUNT);
        command(SOUNDS+p);
        mix.second=(p+1+(int)(i/7)%6)%SOUND_COUNT;
        set_slider(BALANCE,(soak ? i%2 : i==7) ? 35 : 0);
        ULONGLONG until=start+(i+1)*(soak ? 60000ULL : 6000ULL);
        while (GetTickCount64()<until) {
            pump();
            CHECK(playing && !panel);
            ULONGLONG now=GetTickCount64();
            if (now<until)
                MsgWaitForMultipleObjects(0,NULL,FALSE,(DWORD)(until-now),QS_ALLINPUT);
        }
        DWORD handles=0;
        GetProcessHandleCount(GetCurrentProcess(),&handles);
        printf("Step %lu, handles %lu, ",i+1,handles);
        memory(mix.balance ? "mix" : "single");
        fflush(stdout);
    }
    command(STOP);
    CHECK(settled());
    double ms=(double)(process_time()-before)/10000.0;
    double elapsed=(double)(GetTickCount64()-start);
    DWORD cores=GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    printf("%.3f CPU ms in %.0f ms, %.4f%% of one logical CPU, %.5f%% of %lu logical CPUs.\n",
           ms,elapsed,100*ms/elapsed,100*ms/elapsed/cores,cores);
    command(QUIT);
    return TRUE;
}

int main(int argc, char **argv)
{
    if (argc>1 && !strcmp(argv[1],"--instance")) {
        const WCHAR *flag = argc<3 ? L"" : !strcmp(argv[2],"--quit") ? L"--quit" :
                            !strcmp(argv[2],"--startup") ? L"--startup" : L"--portable";
        return run(GetModuleHandleW(NULL),flag);
    }
    BOOL soak=argc>1 && !strcmp(argv[1],"--soak");
    BOOL timed=soak || (argc>1 && !strcmp(argv[1],"--timing"));
    if (!initialize(GetModuleHandleW(NULL),timed)) return 1;
    BOOL ok=timed ? timing(soak) : app_checks(argc>1 && !strcmp(argv[1],"--stress"));
    if (IsWindow(host)) { command(QUIT); settled(); }
    settings_test_cleanup();
    if (ok) puts("Passed. Silent UI, no physical output.");
    return ok ? 0 : 1;
}
