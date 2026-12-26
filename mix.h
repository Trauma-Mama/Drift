#pragma once
#include "presets.h"

/* level uses half percentage points. balance is the second sound's share.
   Each trim is a percentage of that sound's usual level (100 = unchanged). */
typedef struct {
    int preset, tone, second, tone2, balance;
    int level, sensitive, motion;
    int trim[SOUND_COUNT];
} Mix;

static inline Mix default_mix(void)
{
    Mix m = { BROWN, 40, RAIN, 40, 0, 4, 1, 2, {100,100,100,100,100,100,100} };
    return m;
}
