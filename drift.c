/* The tray owns playback, shortcuts and the sleep deadline. */
#include "app.h"
#include "player.h"
#include "startup.h"
#include <shellapi.h>

enum { TRAY_EVENT = WM_APP + 1, SHOW_CONTROLS, CLOCK_ID = 1, ICON_RETRY, WRITE_PREFS, EXIT_LIMIT };
const WCHAR *const sounds[SOUND_COUNT] = {
    L"Brown noise", L"Soft rain", L"Ocean", L"White noise",
    L"Pink noise", L"Steady fan", L"Filtered broadband"
};
const WCHAR *const times[4] = {L"Off", L"15 min", L"30 min", L"60 min"};
static const int minutes[] = {0, 15, 30, 60};
static const int fades[] = {10, 30, 60, 300, 900};
#ifdef QUIET_TEST
static const WCHAR host_class[] = L"DriftSound.Test.3";
static const WCHAR mutex_name[] = L"Local\\DriftSound.Test.3";
#else
static const WCHAR host_class[] = L"DriftSound.Tray.1";
static const WCHAR mutex_name[] = L"Local\\DriftSound.Tray.1";
#endif

HINSTANCE instance;
HWND host;
Settings prefs;
Mix mix;
BOOL playing;
ULONGLONG deadline;
int timer_choice, fade_choice;
const WCHAR *notice;

static HICON icons[2];
static NOTIFYICONDATAW tray;
static UINT taskbar_created;
static BOOL in_tray, tray_v4, quitting, dirty, read_only;
static int prior_level;
static ULONGLONG fade_ms, drawn_seconds;
static void update_tray(void);

void volume_text(WCHAR *value, size_t size, int level)
{
    swprintf_s(value,size,L"%d%ls%%",level/2,(level%2) ? L".5" : L"");
}

void sound_text(WCHAR *value, size_t size, const Mix *m)
{
    if (!m->balance || m->preset == m->second)
        wcscpy_s(value,size,sounds[m->preset]);
    else if (m->balance == 100)
        wcscpy_s(value,size,sounds[m->second]);
    else
        swprintf_s(value,size,L"%ls + %ls",sounds[m->preset],sounds[m->second]);
}

ULONGLONG remaining(void)
{
    ULONGLONG now = GetTickCount64();
    return deadline > now ? deadline - now : 0;
}

static int restart_limit(void)
{
    return min(prefs.ceiling, mix.sensitive ? 4 : 20);
}

static void send_settings(void)
{
    if (playing) player_change(&mix);
}

void refresh(void)
{
    update_tray();
    if (panel) refresh_panel();
}

void refresh_mix(void)
{
    send_settings();
    refresh();
}

static void save_preferences(void)
{
    KillTimer(host,WRITE_PREFS);
    if (!dirty) return;
    if (!read_only && settings_write(&prefs)) dirty = FALSE;
    else {
        notice = L"Can't save settings. Changes apply this session.";
        if (panel) refresh_panel();
    }
}

void preferences_changed(void)
{
    dirty = TRUE;
    if (!SetTimer(host,WRITE_PREFS,400,NULL)) save_preferences();
    refresh_mix();
}

static void report(const WCHAR *message)
{
    notice = message;
    show_panel();
    refresh();
}

void stop_sound(void)
{
    KillTimer(host,CLOCK_ID);
    deadline = 0;
    if (playing) {
        playing = FALSE;
        player_stop();
        mix.level = min(mix.level,restart_limit());
    }
    refresh();
}

/* The fade belongs to the active countdown. Loading a different profile
   affects the next timer without extending or brightening this one. */
static UINT next_tick(ULONGLONG ms, BOOL visible)
{
    if (!ms) return 0;
    return (UINT)(visible ? (ms-1)%1000+1 : ms);
}

void schedule_tick(void)
{
    if (!deadline || !playing) return;
    UINT delay = next_tick(remaining(),panel != NULL);
    if (!delay || !SetTimer(host,CLOCK_ID,delay,NULL)) {
        stop_sound();
        if (delay) report(L"Timer unavailable. Playback stopped.");
    }
}

static void arm_timer(void)
{
    KillTimer(host,CLOCK_ID);
    deadline = 0;
    if (timer_choice && playing) {
        ULONGLONG duration = (ULONGLONG)minutes[timer_choice] * 60000;
        fade_ms = min(duration,(ULONGLONG)fades[fade_choice]*1000);
        deadline = GetTickCount64()+duration;
        schedule_tick();
    }
    if (playing) player_timer(deadline,deadline ? fade_ms : 0);
}

static void timer_tick(void)
{
    if (!deadline || !playing) return;
    ULONGLONG ms = remaining();
    if (!ms) { stop_sound(); return; }
    if (panel && drawn_seconds != (ms+999)/1000) {
        drawn_seconds = (ms+999)/1000;
        redraw_countdown();
    }
    schedule_tick();
}

static void start_sound(void)
{
    if (playing || quitting) return;
    if (player_busy()) { report(L"Still stopping. Try Start again shortly."); return; }
    notice = NULL;
    mix.level = min(mix.level,prefs.ceiling);
    if (!player_start(host,&mix)) {
        report(L"Can't start sound. Check your output device.");
        return;
    }
    playing = TRUE;
    arm_timer();
    refresh();
}

void preview(const Mix *choice)
{
    if (playing) return;
    mix = *choice;
    mix.level = min(prefs.ceiling,min(mix.level,4));
    start_sound();
}

int slider_value(int id)
{
    switch (id) {
    case VOLUME: return mix.level;
    case TONE: return mix.tone;
    case TONE2: return mix.tone2;
    case LIMIT: return prefs.ceiling;
    case BALANCE: return mix.balance;
    case TRIM: return mix.trim[mix.preset];
    default: return 0;
    }
}

int slider_max(int id)
{
    return id == VOLUME ? prefs.ceiling : id == LIMIT ? 200 : 100;
}

void set_slider(int id, int value)
{
    int old = slider_value(id);
    if (id==VOLUME && comparing()) value = min(value,4);
    value = min(slider_max(id),max(id == LIMIT ? 1 : 0,value));
    if (old == value) return;
    switch (id) {
    case VOLUME:
        if (old && !value) prior_level = min(restart_limit(),old);
        mix.level = value;
        break;
    case TONE:
        if (fixed_tone(mix.preset)) return;
        mix.tone = value;
        break;
    case TONE2:
        if (fixed_tone(mix.second)) return;
        mix.tone2 = value;
        break;
    case BALANCE: mix.balance = value; break;
    case TRIM:
        prefs.trim[mix.preset] = mix.trim[mix.preset] = value;
        preferences_changed();
        return;
    case LIMIT:
        prefs.ceiling = value;
        mix.level = min(mix.level,value);
        preferences_changed();
        return;
    default: return;
    }
    send_settings();
    if (id == VOLUME || id == BALANCE) update_tray();
    if (panel) refresh_slider(id);
}

void load_profile(int slot)
{
    if ((unsigned)slot >= SLOTS) return;
    const Profile *p = &prefs.profiles[slot];
    if (!p->name[0]) return;
    mix.preset = p->preset;
    mix.tone = p->tone;
    mix.second = p->second;
    mix.tone2 = p->tone2;
    mix.balance = p->balance;
    mix.motion = p->motion;
    if (!p->level && mix.level) prior_level = min(mix.level,restart_limit());
    mix.level = min(mix.level,p->level);
    if (!deadline) timer_choice = p->timer;
    fade_choice = p->fade;
    refresh_mix();
}

static BOOL bind_key(int i, int key)
{
#ifdef QUIET_TEST
    (void)i;
    return key != 'Q';  /* Simulated conflict. Never claim real shortcuts. */
#else
    return RegisterHotKey(host,i,MOD_CONTROL|MOD_ALT|MOD_NOREPEAT,(UINT)key);
#endif
}

static void release_key(int i)
{
#ifdef QUIET_TEST
    (void)i;
#else
    UnregisterHotKey(host,i);
#endif
}

void change_shortcut(int i, int key)
{
    int old = prefs.keys[i];
    if (old == key) return;
    for (int j=0; j<SHORTCUTS; ++j)
        if (key && prefs.keys[j]==key) { report(L"Another Drift action uses that key."); return; }
    if (old) release_key(i);
    if (key && !bind_key(i,key)) {
        if (old && !bind_key(i,old)) { prefs.keys[i]=0; preferences_changed(); }
        report(L"Shortcut unavailable. Choose a different key.");
        return;
    }
    prefs.keys[i] = key;
    preferences_changed();
}

void command(int id)
{
    if (quitting) return;
    if (id != OPEN && id != OPTIONS) notice = NULL;
    if (comparing()) {
        if (id == START || id == FAVORITE || id == LOUDER || id == TOGGLE ||
            (id >= SOUNDS && id < TIMERS+4)) return;
    }
    if (id >= SOUNDS && id < SOUNDS + SOUND_COUNT) {
        mix.preset = id - SOUNDS;
        send_settings();
    } else if (id >= TIMERS && id < TIMERS + 4) {
        timer_choice = id - TIMERS;
        arm_timer();
        send_settings();
    } else switch (id) {
    case OPEN: show_panel(); return;
    case OPTIONS: show_panel(); if (panel) visit(MENU); return;
    case START: start_sound(); return;
    case STOP: stop_sound(); return;
    case FAVORITE:
        if (playing || prefs.favorite < 0 || !mix.level) return;
        load_profile(prefs.favorite);
        if (mix.level) start_sound();
        return;
    case TOGGLE: if (playing) stop_sound(); else start_sound(); return;
    case ZERO: set_slider(VOLUME,mix.level ? 0 : min(prior_level,restart_limit())); return;
    case SOFTER: set_slider(VOLUME,mix.level - (mix.sensitive ? 2 : 10)); return;
    case LOUDER: set_slider(VOLUME,mix.level + (mix.sensitive ? 2 : 10)); return;
    case LESS_LEVEL: set_slider(VOLUME,mix.level-increment()); return;
    case MORE_LEVEL: set_slider(VOLUME,mix.level+increment()); return;
    case LESS_TONE: set_slider(TONE,mix.tone-5); return;
    case MORE_TONE: set_slider(TONE,mix.tone+5); return;
    case ENABLE_START: case DISABLE_START:
        if (!startup_set(id == ENABLE_START))
            report(L"Couldn't update startup. Check the file path.");
        break;
    case QUIT:
        quitting = TRUE;
        stop_sound();
        if (panel) DestroyWindow(panel);
        save_preferences();
        if (!player_busy() || !SetTimer(host,EXIT_LIMIT,3000,NULL)) DestroyWindow(host);
        return;
    default: page_command(id); return;
    }
    refresh();
}

/* Icons use a dark disk for idle and a light disk during playback. */
static void tray_contents(void)
{
    tray.hIcon = icons[playing ? 1 : 0];
    WCHAR volume[12], name[64];
    volume_text(volume,ARRAYSIZE(volume),mix.level);
    sound_text(name,ARRAYSIZE(name),&mix);
    swprintf_s(tray.szTip,ARRAYSIZE(tray.szTip),L"Drift  |  %ls  |  %ls  |  %ls\nClick for controls. Right-click for options.",
               playing ? (mix.level ? L"Playing" : L"Muted") : L"Stopped",name,volume);
}

static void add_tray(void)
{
    tray.cbSize = sizeof(tray);
    tray.hWnd = host;
    tray.uID = 1;
    tray.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    tray.uCallbackMessage = TRAY_EVENT;
#ifdef QUIET_TEST
    tray.uFlags |= NIF_STATE;
    tray.dwStateMask = tray.dwState = NIS_HIDDEN;
#endif
    tray_contents();
    in_tray = Shell_NotifyIconW(NIM_ADD, &tray) || Shell_NotifyIconW(NIM_MODIFY, &tray);
    if (in_tray) {
        KillTimer(host, ICON_RETRY);
        tray.uVersion = NOTIFYICON_VERSION_4;
        tray_v4 = Shell_NotifyIconW(NIM_SETVERSION, &tray);
    } else {
        SetTimer(host, ICON_RETRY, 3000, NULL);
    }
}

static void update_tray(void)
{
    tray_contents();
    if (in_tray && !Shell_NotifyIconW(NIM_MODIFY, &tray)) add_tray();
}

static void submenu(HMENU menu, const WCHAR *title, const WCHAR *const *items,
                    int count, int base, int selected)
{
    HMENU choices = CreatePopupMenu();
    if (!choices) return;
    for (int i = 0; i < count; ++i)
        AppendMenuW(choices, MF_STRING, base + i, items[i]);
    CheckMenuRadioItem(choices, base, base + count - 1, base + selected, MF_BYCOMMAND);
    if (!AppendMenuW(menu, MF_POPUP, (UINT_PTR)choices, title)) DestroyMenu(choices);
}

static HMENU tray_menu(void)
{
    WCHAR description[90];
    HMENU menu = CreatePopupMenu();
    if (!menu) return NULL;
    AppendMenuW(menu, MF_STRING, OPEN, L"&Open Drift");
    SetMenuDefaultItem(menu, OPEN, FALSE);
    AppendMenuW(menu, MF_STRING, playing ? STOP : START,
                playing ? L"&Stop sound" : L"&Start sound");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    WCHAR volume[12];
    volume_text(volume,ARRAYSIZE(volume),mix.level);
    swprintf_s(description,ARRAYSIZE(description),L"Volume   %ls",volume);
    AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, description);
    AppendMenuW(menu, MF_STRING | (mix.level == 0 ? MF_GRAYED : 0), SOFTER,
                mix.sensitive ? L"Volume &down     -1" : L"Volume &down     -5");
    AppendMenuW(menu, MF_STRING | (mix.level >= prefs.ceiling ? MF_GRAYED : 0), LOUDER,
                mix.sensitive ? L"Volume &up          +1" : L"Volume &up          +5");
    AppendMenuW(menu, MF_STRING, ZERO, mix.level ? L"&Mute" : L"Un&mute");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    swprintf_s(description, ARRAYSIZE(description), mix.balance ? L"Primary     %ls" : L"Sound     %ls", sounds[mix.preset]);
    submenu(menu, description, sounds, SOUND_COUNT, SOUNDS, mix.preset);
    swprintf_s(description, ARRAYSIZE(description), L"Sleep timer     %ls", times[timer_choice]);
    submenu(menu, description, times, 4, TIMERS, timer_choice);
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, OPTIONS, L"S&ettings");
    BOOL enabled = startup_enabled();
    AppendMenuW(menu, MF_STRING | (enabled ? MF_CHECKED : 0),
                enabled ? DISABLE_START : ENABLE_START, L"Start with &Windows");
    AppendMenuW(menu, MF_STRING, QUIT, L"&Quit Drift");
    return menu;
}

static void show_menu(WPARAM position)
{
    HMENU menu = tray_menu();
    if (!menu) return;
    POINT p = {GET_X_LPARAM(position),GET_Y_LPARAM(position)};
    if (!tray_v4 || (p.x == -1 && p.y == -1)) GetCursorPos(&p);
    SetForegroundWindow(host);
    int pick = (int)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON |
                                 TPM_BOTTOMALIGN | TPM_RIGHTALIGN, p.x, p.y, 0, host, NULL);
    DestroyMenu(menu);
    PostMessageW(host, WM_NULL, 0, 0);
    if (pick) command(pick);
}

static LRESULT CALLBACK tray_proc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    if (taskbar_created && m == taskbar_created) {
        add_tray();  /* Explorer restarted. */
        return 0;
    }
    switch (m) {
    case SHOW_CONTROLS: show_panel(); return 0;
    case TRAY_EVENT:
        switch (LOWORD(lp)) {
        case NIN_SELECT: case NIN_KEYSELECT: show_panel(); break;
        case WM_CONTEXTMENU: show_menu(wp); break;
        case WM_LBUTTONUP: if (!tray_v4) show_panel(); break;
        case WM_RBUTTONUP: if (!tray_v4) show_menu(0); break;
        case WM_MBUTTONUP: if (playing) stop_sound(); break;
        }
        return 0;
    case WM_CLOSE: command(QUIT); return 0;
    case WM_HOTKEY: {
        const int actions[] = {FAVORITE,SOFTER,LOUDER,STOP};
        if (wp < SHORTCUTS && prefs.keys[wp] && HIWORD(lp) == prefs.keys[wp])
            command(actions[wp]);
        return 0;
    }
    case WM_TIMER:
        if (wp == EXIT_LIMIT && quitting) { DestroyWindow(w); return 0; }
        if (wp == WRITE_PREFS) save_preferences();
        if (wp == CLOCK_ID) timer_tick();
        if (wp == ICON_RETRY && !in_tray) add_tray();
        return 0;
    case WM_POWERBROADCAST:
        if (wp == PBT_APMSUSPEND && playing) stop_sound();
        return TRUE;
    case WM_PLAYER_DONE: {
        BOOL normal = player_finish();
        if (quitting) DestroyWindow(w);
        else if (!normal) {
            stop_sound();
            if (panel && comparing()) visit(FIND);
            report(L"Audio unavailable. Check your output device.");
        } else refresh();
        return 0;
    }
    case WM_QUERYENDSESSION:
        save_preferences();
        return TRUE;
    case WM_DISPLAYCHANGE:
        if (panel) SendMessageW(panel,WM_DISPLAYCHANGE,wp,lp);
        return 0;
    case WM_ENDSESSION:
        if (wp && playing) stop_sound();
        return 0;
    case WM_DESTROY:
        for (int i=0; i<SHORTCUTS; ++i) if (prefs.keys[i]) release_key(i);
        if (playing) player_stop();
        playing = FALSE;
        if (panel) DestroyWindow(panel);
        Shell_NotifyIconW(NIM_DELETE, &tray);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

static BOOL initialize(HINSTANCE app, BOOL portable)
{
    instance = app;
    read_only = !settings_read(&prefs);
    if (read_only) notice = L"Settings unreadable. Using temporary quiet defaults.";
    mix = default_mix();
    mix.sensitive = prefs.sensitive;
    mix.motion = prefs.motion;
    mix.level = prior_level = restart_limit();
    memcpy(mix.trim,prefs.trim,sizeof(mix.trim));
    fade_choice = prefs.fade;
    int size = GetSystemMetrics(SM_CXSMICON);
    for (int i = 0; i < 2; ++i)
        icons[i] = (HICON)LoadImageW(instance, MAKEINTRESOURCEW(101 + i), IMAGE_ICON,
                                    size, size, LR_SHARED);
    WNDCLASSW wc = {0};
    wc.hInstance = instance;
    wc.hIcon = icons[0];
    wc.lpszClassName = host_class;
    wc.lpfnWndProc = tray_proc;
    if (!RegisterClassW(&wc)) return FALSE;
    if (!register_panel()) return FALSE;
    taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
    host = CreateWindowExW(0, host_class, L"Drift tray", WS_POPUP, 0,0,0,0,
                           NULL,NULL, instance,NULL);
    if (!host) return FALSE;
    for (int i=0; i<SHORTCUTS; ++i) {
        if (prefs.keys[i] && !bind_key(i,prefs.keys[i])) {
            prefs.keys[i] = 0;
            notice = L"A shortcut is in use. Check Settings.";
        }
    }
    add_tray();
    if (!portable && !startup_init()) notice = L"Startup unavailable. Check the file path.";
    return TRUE;
}

static int run(HINSTANCE app, const WCHAR *args)
{
    if (!wcscmp(args,L"--quit")) {
        HWND existing = FindWindowW(host_class, NULL);
        if (existing) PostMessageW(existing, WM_CLOSE, 0, 0);
        return 0;
    }
    HANDLE single = CreateMutexW(NULL, FALSE, mutex_name);
    if (!single) return 1;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (wcscmp(args, L"--startup")) {
            HWND existing = FindWindowW(host_class, NULL);
            if (existing) {
#ifndef QUIET_TEST
                DWORD pid = 0;
                GetWindowThreadProcessId(existing, &pid);
                AllowSetForegroundWindow(pid);
#endif
                PostMessageW(existing, SHOW_CONTROLS, 0, 0);
            }
        }
        CloseHandle(single);
        return 0;
    }
    if (!initialize(app, !wcscmp(args,L"--portable"))) { CloseHandle(single); return 1; }
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (panel && panel_key(&msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    CloseHandle(single);
    return 0;
}

#ifdef QUIET_TEST
#include "ui_test.h"
#else
int WINAPI wWinMain(_In_ HINSTANCE app, _In_opt_ HINSTANCE previous,
                    _In_ PWSTR args, _In_ int show)
{
    (void)previous;
    (void)show;
    return run(app,args);
}
#endif
