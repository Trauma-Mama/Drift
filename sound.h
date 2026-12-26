#ifndef SOUND_H
#define SOUND_H

/* Mono, signed 16-bit PCM at 44.1 or 48 kHz. No allocation, files or audio
   devices. All levels describe the digital signal, not listening volume. */
#include <math.h>
#include <emmintrin.h>
#include "presets.h"

#if defined(_MSC_VER)
#define DSP_INLINE static __forceinline
#else
#define DSP_INLINE static inline
#endif

typedef struct {
    float a, b, scale;
    float low, high;
} NoiseBand;

typedef struct {
    unsigned rng, rate;
    float tone, smooth;
    int preset, active[SOUND_COUNT], count;
    float weight[SOUND_COUNT], delta[SOUND_COUNT];
    unsigned fading, duration;
    float movement;
    NoiseBand brown[2], rain[2], ocean[2], air[2];
    float swell, swellStep;
    float pink[7];
    float rotorA, rotorB, drive, rotor1, rotor2;
    float gain, gainTarget, lowpass;
    int cutoffTone;
} Sound;

/* Subtract two first-order low-pass filters driven by the same noise.
   The lower cutoff removes DC and stops low-frequency drift. Use their
   variances and covariance to set roughly equal RMS across the bands. */
static NoiseBand noise_band(unsigned rate, double lower, double upper)
{
    double k = -6.283185307179586 / rate;
    double a = 1.0 - exp(k * lower), b = 1.0 - exp(k * upper);
    double power = a/(2-a) + b/(2-b) - 2*a*b/(a+b-a*b);
    NoiseBand band = { (float)a, (float)b, (float)sqrt(3.0/power), 0, 0 };
    return band;
}

DSP_INLINE float noise_sample(NoiseBand *band, float input)
{
    band->low  += band->a * (input - band->low);
    band->high += band->b * (input - band->high);
    return (band->high - band->low) * band->scale;
}

/* Brown, rain, surf and fan: Tone blends darker and brighter airflow. */
DSP_INLINE float colored(NoiseBand pair[2], float white, float tone)
{
    float dark = noise_sample(&pair[0], white);
    float bright = noise_sample(&pair[1], white);
    return dark + (bright - dark) * tone;
}

static float sound_unit(int value)
{
    return value < 0 ? 0.0f : value > 100 ? 1.0f : (float)value * 0.01f;
}

/* Filtered broadband: move the -3 dB point from 300 Hz to 12 kHz on a
   logarithmic scale. A first-order low-pass with coefficient a has output
   variance a/(3*(2-a)) for uniform input. Smooth its compensating gain,
   then recover a from that gain so both always move together. */
static float filter_gain(unsigned rate, int tone)
{
    double cutoff = filtered_cutoff(tone);
    double c = 1 - cos(6.283185307179586 * cutoff / rate);
    double a = sqrt(c*c + 2*c) - c;
    return (float)sqrt(3*(2-a)/a);
}

static void sound_init(Sound *s, unsigned rate, unsigned seed, int preset, int tone)
{
    Sound blank = {0};
    *s = blank;
    s->rate = rate;
    s->rng = seed ? seed : 1;
    s->tone = sound_unit(tone);
    s->smooth = 1.0f / (0.16f * (float)rate);
    s->preset = (unsigned)preset < SOUND_COUNT ? preset : BROWN;
    s->weight[s->preset] = 1;
    s->movement = 1;
    s->swellStep = 1.0f / (2.4f * (float)rate);
    s->brown[0] = noise_band(rate, 24, 55);
    s->brown[1] = noise_band(rate, 42, 260);
    s->rain[0]  = noise_band(rate, 160, 880);
    s->rain[1]  = noise_band(rate, 510, 3700);
    s->ocean[0] = noise_band(rate, 64, 250);
    s->ocean[1] = noise_band(rate, 105, 1250);
    s->air[0]   = noise_band(rate, 65, 370);
    s->air[1]   = noise_band(rate, 110, 2400);

    /* Fan: a broad 165 Hz resonance driven by the random airflow.
       No oscillator, recorded loop or changing envelope. */
    double w = 6.283185307179586 * 165 / rate;
    double a = sin(w) / 5; /* Q = 2.5 */
    s->rotorA = (float)(2*cos(w)/(1+a));
    s->rotorB = (float)((1-a)/(1+a));
    s->drive = (float)sqrt(3*a/(1+a));
    s->cutoffTone = tone;
    s->gain = s->gainTarget = filter_gain(rate, tone);
}

/* Pink: approximate a 1/sqrt(frequency) amplitude response with seven
   exponentially spaced low-pass filters. Double the weight for each
   fourfold increase in time constant, correcting the two outer edges.
   The final factor normalizes RMS for uniform input. */
DSP_INLINE float pink_sample(float state[7], float white)
{
    static const float a[7] = { 1.0f/2, 1.0f/5, 1.0f/17, 1.0f/65,
                                1.0f/257, 1.0f/1025, 1.0f/4097 };
    static const float weight[7] = { 1.6f, 2, 4, 8, 16, 32, 128 };
    float sum = 0.4f * white;
    for (int i = 0; i < 7; ++i) {
        state[i] += a[i] * (white - state[i]);
        sum += weight[i] * state[i];
    }
    return sum * 0.40914149f;
}

DSP_INLINE float sound_surf(Sound *s, float white, float base)
{
    /* Waves swell smoothly, then recede more slowly. Vary their timing. */
    s->swell += s->swellStep;
    if (s->swell >= 1) {
        s->swell = 1;
        s->swellStep = -1.0f / ((5.0f + white) * (float)s->rate);
    } else if (s->swell <= 0) {
        s->swell = 0;
        s->swellStep = 1.0f / ((2.5f + 0.6f*white) * (float)s->rate);
    }
    float wave = s->swell * s->swell * (3 - 2*s->swell);
    float natural = 0.68f + 0.60f * wave;
    /* Keep the wave clock running even at zero depth. The Natural
       setting retains the original float operations exactly. */
    float gain = s->movement == 1 ? natural :
                 0.98f + s->movement * (natural - 0.98f);
    return base * gain;
}

DSP_INLINE float sound_fan(Sound *s, float white, float base)
{
    float rotor = s->drive * white + s->rotor1;
    s->rotor1 = s->rotorA * rotor + s->rotor2;
    s->rotor2 = -s->drive * white - s->rotorB * rotor;
    return 0.4f * rotor + 0.72f * base;
}

DSP_INLINE float sound_voice(Sound *s, int preset, float white)
{
    switch (preset) {
    case BROWN: return colored(s->brown, white, s->tone);
    case RAIN:  return colored(s->rain, white, s->tone);
    case OCEAN: {
        return sound_surf(s, white, colored(s->ocean, white, s->tone));
    }
    /* Fixed spectra: Tone does not change White or Pink. */
    case WHITE: return white * 1.73205081f;
    case PINK: return pink_sample(s->pink, white);
    case FAN: {
        return sound_fan(s, white, colored(s->air, white, s->tone));
    }
    case FILTERED: {
        s->gain += (s->gainTarget - s->gain) * s->smooth;
        float a = 6 / (s->gain * s->gain + 3);
        s->lowpass += a * (white - s->lowpass);
        return s->lowpass * s->gain;
    }
    default: return 0;
    }
}

/* Restart a crossfade from the actual mixture on rapid changes.
   A sound not in the mix does no work. Once settled only one path runs. */
static void sound_switch(Sound *s, int preset, unsigned duration)
{
    s->preset = preset;
    s->duration = s->fading = duration;
    s->count = 0;
    for (int p = 0; p < SOUND_COUNT; ++p) {
        if (p == preset || s->weight[p] > 0) {
            s->active[s->count++] = p;
            float target = p == preset ? 1.0f : 0.0f;
            /* Keep the classic sequence of additions. Three-second fades
               interpolate from the start value to avoid accumulated error. */
            s->delta[p] = duration > s->rate ? s->weight[p]
                : (target - s->weight[p]) / (float)duration;
        }
    }
}

static float sound_mix(Sound *s, float white, const float *trim)
{
    if (!s->fading) return sound_voice(s, s->preset, white) * trim[s->preset];
    float sum = 0;
    for (int i = 0; i < s->count; ++i) {
        int p = s->active[i];
        sum += sound_voice(s, p, white) * trim[p] * s->weight[p];
        if (s->duration > s->rate) {
            float t = (float)(s->duration - s->fading + 1) / (float)s->duration;
            float target = p == s->preset ? 1.0f : 0.0f;
            s->weight[p] = s->delta[p] + (target - s->delta[p])*t;
        } else {
            s->weight[p] += s->delta[p];
        }
    }
    if (--s->fading == 0) {
        for (int p = 0; p < SOUND_COUNT; ++p)
            s->weight[p] = p == s->preset ? 1.0f : 0.0f;
    }
    return sum;
}

DSP_INLINE float noise_input(Sound *s)
{
    /* xorshift32. The high bits give a uniform sample in [-1,1). */
    unsigned r = s->rng;
    r ^= r << 13;
    r ^= r >> 17;
    r ^= r << 5;
    s->rng = r;
    return (float)(r >> 8) * (1.0f / 8388608.0f) - 1.0f;
}

DSP_INLINE short sound_pcm(float y)
{
#ifdef DRIFT_CHECK_SAMPLE
    DRIFT_CHECK_SAMPLE(y);
#endif
    /* Rounded peaks, with an absolute ceiling below 22% of full scale. */
    float a = y < 0 ? -y : y;
    if (a > 0.15f) {
        float excess = a - 0.15f;
        a = 0.15f + 0.065f * excess / (0.065f + excess);
        y = y < 0 ? -a : a;
    }
    return (short)(y * 32767.0f);
}

/* Use a constant preset per loop so that the compiler drops all other
   paths. This is only called when every control is at a fixed point. */
DSP_INLINE void sound_steady(Sound *s, short *mono, int n, int preset,
                             float trim, float level)
{
    /* SSE2, part of the x64 baseline. Independent one-pole updates
       can run in parallel without changing any accumulation order. */
    NoiseBand *band = preset == BROWN ? s->brown : preset == RAIN ? s->rain :
                       preset == OCEAN ? s->ocean : s->air;
    __m128 k = _mm_setr_ps(band[0].a, band[0].b, band[1].a, band[1].b);
    __m128 v = _mm_setr_ps(band[0].low, band[0].high, band[1].low, band[1].high);
    __m128 p = _mm_loadu_ps(s->pink);
    __m128 q = _mm_setr_ps(s->pink[4],s->pink[5],s->pink[6],0);
    const __m128 ka = _mm_setr_ps(1.0f/2,1.0f/5,1.0f/17,1.0f/65);
    const __m128 kb = _mm_setr_ps(1.0f/257,1.0f/1025,1.0f/4097,0);
    float a = 6 / (s->gain * s->gain + 3);
    float lowpass = s->lowpass;
    for (int i = 0; i < n; ++i) {
        float white = noise_input(s);
        float noise;
        if (preset == FILTERED) {
            lowpass += a * (white - lowpass);
            noise = lowpass * s->gain;
        } else if (preset == PINK) {
            __m128 in = _mm_set1_ps(white);
            p = _mm_add_ps(p, _mm_mul_ps(ka, _mm_sub_ps(in, p)));
            q = _mm_add_ps(q, _mm_mul_ps(kb, _mm_sub_ps(in, q)));
            float terms[8];
            _mm_storeu_ps(terms, _mm_mul_ps(p, _mm_setr_ps(1.6f,2,4,8)));
            _mm_storeu_ps(terms+4, _mm_mul_ps(q, _mm_setr_ps(16,32,128,0)));
            noise = (0.4f * white + terms[0] + terms[1] + terms[2] + terms[3]
                               + terms[4] + terms[5] + terms[6]) * 0.40914149f;
        } else if (preset == WHITE) {
            noise = sound_voice(s, preset, white);
        } else {
            v = _mm_add_ps(v, _mm_mul_ps(k, _mm_sub_ps(_mm_set1_ps(white), v)));
            float t[4];
            _mm_storeu_ps(t, v);
            float dark = (t[1] - t[0]) * band[0].scale;
            float bright = (t[3] - t[2]) * band[1].scale;
            noise = dark + (bright - dark) * s->tone;
            if (preset == OCEAN) noise = sound_surf(s, white, noise);
            if (preset == FAN) noise = sound_fan(s, white, noise);
        }
        mono[i] = sound_pcm(noise * trim * level);
    }
    if (preset == PINK) {
        _mm_storeu_ps(s->pink, p);
        float t[4];
        _mm_storeu_ps(t, q);
        for (int j = 0; j < 3; ++j) s->pink[4+j] = t[j];
    }
    if (preset == BROWN || preset == RAIN || preset == OCEAN || preset == FAN) {
        float t[4];
        _mm_storeu_ps(t, v);
        band[0].low = t[0]; band[0].high = t[1];
        band[1].low = t[2]; band[1].high = t[3];
    }
    if (preset == FILTERED) s->lowpass = lowpass;
}

#undef DSP_INLINE

/* A muted layer can change selection immediately without moving its
   random stream. Audible selection changes always start at the live mix. */
static void sound_select(Sound *s, int preset, int tone, unsigned duration, int muted)
{
    if (muted) {
        if (preset != s->preset || s->fading) {
            s->preset = preset;
            s->fading = 0;
            for (int p = 0; p < SOUND_COUNT; ++p)
                s->weight[p] = p == preset ? 1.0f : 0.0f;
        }
        s->tone = sound_unit(tone);
    } else if (preset != s->preset) {
        sound_switch(s, preset, duration);
    }
    if (s->cutoffTone != tone) {
        s->cutoffTone = tone;
        s->gainTarget = filter_gain(s->rate, tone);
        if (s->weight[FILTERED] == 0) s->gain = s->gainTarget;
    }
    if (muted) s->gain = s->gainTarget;
}

/* Test the next actual float value, not proximity to the target.
   A settled control can still differ from its requested value. */
static int sound_settled(const Sound *s, float brightness)
{
    return !s->fading && s->tone + (brightness - s->tone)*s->smooth == s->tone &&
           (s->preset != FILTERED ||
            s->gain + (s->gainTarget - s->gain)*s->smooth == s->gain);
}

/* A separate constant per call lets the optimizer specialize each loop. */
static void sound_solo(Sound *s, short *mono, int n, float trim, float level)
{
    switch (s->preset) {
    case BROWN:    sound_steady(s, mono, n, BROWN, trim, level); break;
    case RAIN:     sound_steady(s, mono, n, RAIN, trim, level); break;
    case OCEAN:    sound_steady(s, mono, n, OCEAN, trim, level); break;
    case WHITE:    sound_steady(s, mono, n, WHITE, trim, level); break;
    case PINK:     sound_steady(s, mono, n, PINK, trim, level); break;
    case FAN:      sound_steady(s, mono, n, FAN, trim, level); break;
    case FILTERED: sound_steady(s, mono, n, FILTERED, trim, level); break;
    }
}
#endif
