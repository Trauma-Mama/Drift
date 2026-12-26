#pragma once
#include <windows.h>
#include "mix.h"

enum { SLOTS = 5, NAME_LEN = 33, SHORTCUTS = 4 };
typedef struct {
    int preset, tone, second, tone2, balance, motion;
    int level, timer, fade;
    WCHAR name[NAME_LEN];  /* Empty for an unused slot. */
} Profile;

typedef struct {
    int sensitive, ceiling, fade, motion;
    int trim[SOUND_COUNT];
    int theme, brightness, zoom, tips, minimal;
    int favorite, keys[SHORTCUTS];
    Profile profiles[SLOTS];
} Settings;

void settings_defaults(Settings *s);
BOOL settings_read(Settings *s);
BOOL settings_write(const Settings *s);

#ifdef QUIET_TEST
void settings_test_cleanup(void);
#endif
