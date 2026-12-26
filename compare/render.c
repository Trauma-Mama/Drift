/* Compile as two separate programs to avoid any shared DSP code. */
#ifdef REF_BUILD
#include <sound.h>
void run_ref(unsigned rate, unsigned seed, short *pcm, int n, int preset, int tone, int level)
{
    static Sound s;
    if (rate) sound_init(&s, rate, seed, preset, tone);
    sound_render(&s, pcm, n, preset, tone, level);
}
#else
#include <mixer.h>
void run_new(unsigned rate, unsigned seed, short *pcm, int n, int preset, int tone, int level)
{
    static Mixer s;
    Mix m = default_mix();
    m.sensitive = 0;
    m.preset = preset;
    m.tone = tone;
    m.level = level*2;
    if (rate) mixer_init(&s, rate, seed, &m);
    mixer_render(&s, pcm, n, &m);
}
#endif
_Static_assert(SOUND_COUNT == 7, "Requires seven presets");
