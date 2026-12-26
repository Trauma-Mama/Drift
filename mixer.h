#pragma once
#include "mix.h"
#include "sound.h"

/* Slots 0..SOUND_COUNT-1 are the per-sound trims. Both layers share
   those controls and a single master envelope and output limiter. */
enum { MIX_BALANCE = SOUND_COUNT, MIX_DEPTH, MIX_CONTROLS };

typedef struct {
    float from, to;
    unsigned length, left;
} MixRamp;

typedef struct {
    Sound a, b;
    unsigned intro, age, remaining;
    float level, target, step;
    float value[MIX_CONTROLS];
    MixRamp ramp[MIX_CONTROLS];
    int changing;
} Mixer;

static inline float mix_share(const Mix *m)
{
    /* Identical selections collapse to the primary, including its tone. */
    return m->preset == m->second ? 0 : sound_unit(m->balance);
}

static inline void mixer_init(Mixer *s, unsigned rate, unsigned seed, const Mix *m)
{
    Mixer blank = {0};
    *s = blank;
    sound_init(&s->a, rate, seed, m->preset, m->tone);
    sound_init(&s->b, rate, seed ^ 0x9e3779b9u, m->second, m->tone2);
    s->intro = rate * (m->sensitive ? 8u : 2u);
    for (int i = 0; i < SOUND_COUNT; ++i) s->value[i] = sound_unit(m->trim[i]);
    s->value[MIX_BALANCE] = mix_share(m);
    s->value[MIX_DEPTH] = (float)m->motion * 0.5f;
    for (int i = 0; i < MIX_CONTROLS; ++i) s->ramp[i].to = s->value[i];
}

/* Retarget from the current sample. The first sample of a new ramp
   keeps the old value, and the exact target holds after length frames. */
static inline void mix_request(Mixer *s, int i, float to, unsigned length)
{
    MixRamp *r = &s->ramp[i];
    if (r->to == to) return;
    r->from = s->value[i];
    r->to = to;
    r->length = r->left = length;
    s->changing = 1;
}

static inline void mix_advance(Mixer *s)
{
    s->changing = 0;
    for (int i = 0; i < MIX_CONTROLS; ++i) {
        MixRamp *r = &s->ramp[i];
        if (!r->left) continue;
        if (--r->left == 0) {
            s->value[i] = r->to;
        } else {
            float t = (float)(r->length - r->left) / (float)r->length;
            s->value[i] = r->from + (r->to - r->from)*t;
            s->changing = 1;
        }
    }
}

static inline void mix_controls(Mixer *s, const Mix *m)
{
    unsigned rate = s->a.rate;
    unsigned fade = m->sensitive ? 3*rate : rate*350/1000;
    float share = mix_share(m);
    mix_request(s, MIX_BALANCE, share, fade);
    mix_request(s, MIX_DEPTH, (float)m->motion * 0.5f, fade);
    for (int i = 0; i < SOUND_COUNT; ++i) {
        float trim = sound_unit(m->trim[i]);
        unsigned ms = trim == 0 ? 40 : trim < s->value[i] ? 100 : 450;
        mix_request(s, i, trim, rate*ms/1000);
    }

    float now = s->value[MIX_BALANCE];
    sound_select(&s->a, m->preset, m->tone, fade, now == 1);
    sound_select(&s->b, m->second, m->tone2, fade, now == 0);

    /* Half-percent steps preserve the original curve at whole percents.
       Mute always wins over the longer start and sound change times. */
    float volume = (float)m->level * 0.005f;
    float target = volume * (0.086f - 0.028f * volume);
    if (s->target != target) {
        unsigned ms = target == 0 ? 40 : target < s->level ? 100 : 450;
        s->remaining = ms * rate / 1000;
        s->target = target;
        s->step = (target - s->level) / (float)s->remaining;
    }
}

static inline float mix_layer(Sound *v, float tone, const float *value)
{
    v->tone += (tone - v->tone) * v->smooth;
    v->movement = value[MIX_DEPTH];
    return sound_mix(v, noise_input(v), value);
}

static inline void mixer_render(Mixer *s, short *pcm, int n, const Mix *m)
{
    mix_controls(s, m);
    float ta = sound_unit(m->tone), tb = sound_unit(m->tone2);
    float share = s->value[MIX_BALANCE];

    /* Preserve the optimized single-sound path at either endpoint. */
    if (!s->changing && !s->remaining && s->age >= s->intro &&
        (share == 0 || share == 1)) {
        Sound *solo = share == 0 ? &s->a : &s->b;
        if (sound_settled(solo, share == 0 ? ta : tb)) {
            solo->movement = s->value[MIX_DEPTH];
            sound_solo(solo, pcm, n, s->value[solo->preset], s->level);
            return;
        }
    }

    for (int i = 0; i < n; ++i) {
        /* Complementary weights avoid gain boosts for correlated signals.
           Completely inaudible slots freeze, including the random stream. */
        float b = s->value[MIX_BALANCE];
        float sum = b == 1 ? 0 : (1-b) * mix_layer(&s->a, ta, s->value);
        if (b != 0) sum += b * mix_layer(&s->b, tb, s->value);
        if (s->changing) mix_advance(s);
        if (s->remaining) {
            s->level += s->step;
            if (--s->remaining == 0) s->level = s->target;
        }
        float y = sum * s->level;
        if (s->age < s->intro) {
            float t = (float)s->age++ / (float)s->intro;
            y *= t * t * (3 - 2*t);
        }
        pcm[i] = sound_pcm(y);
    }
    if (s->a.tone < 1e-8f) s->a.tone = 0;
    if (s->b.tone < 1e-8f) s->b.tone = 0;
}
