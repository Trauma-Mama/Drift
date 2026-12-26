#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <wchar.h>
#include "settings.h"

enum {
    OPEN = 100, START, STOP, QUIT, ENABLE_START, DISABLE_START,
    SOFTER, LOUDER, ZERO, TOGGLE, OPTIONS, BACK, FAVORITE,
    SOUNDS = 200, TIMERS = 210, VOLUME = 220, TONE,
    LESS_LEVEL, MORE_LEVEL, LESS_TONE, MORE_TONE,
    LIMIT, BALANCE, TONE2, TRIM, NAME_FIELD,
    PAGE_LINK = 300, ROW = 400, SLOT = 500, PREVIEW_A = SLOT + SLOTS, PREVIEW_B,
    BETTER, SAME, WORSE, KEEP, CANCEL_SEARCH, SAVE, RENAME, LOAD_PROFILE, STAR
};
enum Page {
    MAIN, MINI, MENU, LISTENING, MIXER, PROFILES, DISPLAY, SHORTCUTS_PAGE,
    FIND, PROFILE, COMPARE, RESULT
};
enum { KEY_FAVORITE, KEY_DOWN, KEY_UP, KEY_STOP };

extern HINSTANCE instance;
extern HWND host, panel;
extern const WCHAR *const sounds[SOUND_COUNT], *const times[4];
extern const WCHAR *notice;
extern Settings prefs;
extern Mix mix;
extern int timer_choice, fade_choice;
extern BOOL playing;
extern ULONGLONG deadline;
extern enum Page page;

static inline BOOL comparing(void) { return page == COMPARE || page == RESULT; }
static inline BOOL fixed_tone(int sound) { return sound == WHITE || sound == PINK; }
static inline int increment(void) { return mix.sensitive ? 1 : 2; }
static inline enum Page home(void) { return prefs.minimal ? MINI : MAIN; }

void command(int id);
void set_slider(int id, int value);
int slider_value(int id);
int slider_max(int id);
void refresh(void);
void refresh_mix(void);
void preferences_changed(void);
void change_shortcut(int i, int key);
void load_profile(int slot);
void stop_sound(void);
void preview(const Mix *choice);
void schedule_tick(void);
ULONGLONG remaining(void);
void volume_text(WCHAR *value, size_t size, int level);
void sound_text(WCHAR *value, size_t size, const Mix *m);

/* The tray owns the session even when no controls exist. */
BOOL register_panel(void);
void show_panel(void);
void visit(enum Page destination);
void refresh_panel(void);
void refresh_slider(int id);
void redraw_countdown(void);
BOOL panel_key(const MSG *msg);

typedef struct {
    int id, x, y, width, height;
    const WCHAR *name;
} Control;

void build_page(void);
void page_command(int id);
void leave_search(void);
void add_control(int id, int x, int y, int width, int height, const WCHAR *name);
void add_label(int x, int y, int width, const WCHAR *name);
const WCHAR *page_title(void);
void row_value(int index, WCHAR *value, size_t size);

#ifdef QUIET_TEST
BOOL panel_checks(void);
BOOL options_checks(void);

#endif
