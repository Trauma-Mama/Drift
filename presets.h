#ifndef DRIFT_PRESETS_H
#define DRIFT_PRESETS_H
#include <math.h>

enum { BROWN, RAIN, OCEAN, WHITE, PINK, FAN, FILTERED, SOUND_COUNT };

/* Logarithmic slider spanning a factor of 40. */
static inline double filtered_cutoff(int tone)
{
    if (tone <= 0) return 300.0;
    if (tone >= 100) return 12000.0;
    return 300.0 * exp(3.6888794541139363 * tone / 100.0);
}
#endif
