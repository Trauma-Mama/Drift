/* Standalone offline checks. No playback or Windows audio APIs. */
#include <stdio.h>
#include "mixer.h"

/* Classic solo controls, as in the v1.2 reference tests. */
static Mix classic(int preset, int tone, int level)
{
    Mix m = default_mix();
    m.preset = preset;
    m.tone = tone;
    m.level = level < 0 ? 0 : level * 2;
    m.sensitive = 0;
    return m;
}

static void sound_init_test(Mixer *s, unsigned rate, unsigned seed, int preset, int tone)
{
    Mix m = classic(preset, tone, 10);
    mixer_init(s, rate, seed, &m);
}

static void sound_render(Mixer *s, short *pcm, int n, int preset, int tone, int level)
{
    Mix m = classic(preset, tone, level);
    mixer_render(s, pcm, n, &m);
}

static int failures;
#define CHECK(cond) do { if (!(cond)) { \
    fprintf(stderr, "Line %d: %s failed\n", __LINE__, #cond); ++failures; \
} } while (0)

typedef struct {
    double rms, roughness, peak;
} Stats;

/* Roughness is RMS first difference divided by RMS level. A brighter
   sound should have a larger value, independently of playback gain. */
static Stats measure(Mixer *s, int count, int preset, int tone, int level)
{
    short buffer[521];
    double xx = 0, dd = 0, peak = 0, last = 0;
    for (int left = count; left > 0; ) {
        int n = left < 521 ? left : 521;
        sound_render(s, buffer, n, preset, tone, level);
        for (int i = 0; i < n; ++i) {
            double x = buffer[i] / 32768.0, d = x - last;
            if (fabs(x) > peak) peak = fabs(x);
            xx += x*x;
            dd += d*d;
            last = x;
        }
        left -= n;
    }
    CHECK(peak <= 0.22);
    Stats out = { sqrt(xx/count), xx == 0 ? 0 : sqrt(dd/xx), peak };
    return out;
}

/* Estimate power at chosen frequencies from the final PCM stream. The
   Hann window reduces leakage. Goertzel evaluates one frequency at a time.
   Every run starts with the same seed so the input noise cancels in ratios. */
static void spectrum(int rate, int preset, int tone, const double *frequency,
                     double *power, int n)
{
    enum { length = 4096, blocks = 80 };
    double window[length], x[length];
    short pcm[length];
    Mixer s;
    sound_init_test(&s, (unsigned)rate, 9001, preset, tone);
    measure(&s, rate*2, preset, tone, 15);
    for (int i = 0; i < length; ++i)
        window[i] = 0.5 - 0.5*cos(6.283185307179586*i/length);
    for (int k = 0; k < n; ++k) power[k] = 0;
    for (int block = 0; block < blocks; ++block) {
        sound_render(&s, pcm, length, preset, tone, 15);
        for (int i = 0; i < length; ++i) x[i] = window[i] * pcm[i];
        for (int k = 0; k < n; ++k) {
            double c = 2*cos(6.283185307179586*frequency[k]/rate);
            double b = 0, a = 0;
            for (int i = 0; i < length; ++i) {
                double t = x[i] + c*b - a;
                a = b;
                b = t;
            }
            power[k] += b*b + a*a - c*b*a;
        }
    }
}

static void check_spectrum(int rate)
{
    enum { bins = 10 };
    const double f[bins] = { 50, 100, 165, 250, 500, 1000, 2000, 4000, 8000, 16000 };
    double white[bins], pink[bins], fan[bins], flat = 0, deviation = 0;
    spectrum(rate, WHITE, 40, f, white, bins);
    spectrum(rate, PINK, 40, f, pink, bins);
    spectrum(rate, FAN, 40, f, fan, bins);
    for (int k = 0; k < bins; ++k) flat += white[k]/bins;
    for (int k = 0; k < bins; ++k) {
        /* White has equal power per Hz. Pink power per Hz falls as 1/f. */
        CHECK(fabs(10*log10(white[k]/flat)) < 2);
        double ratio = (f[k]*pink[k]/white[k]) / (f[5]*pink[5]/white[5]);
        double error = fabs(10*log10(ratio));
        CHECK(error < 1);
        if (error > deviation) deviation = error;
    }
    /* Fan resonance rises above the noise on either side. */
    CHECK(fan[2]/white[2] > 2*fan[1]/white[1]);
    CHECK(fan[2]/white[2] > 2*fan[3]/white[3]);
    printf("  White / pink / fan checks, largest pink error %.2f dB\n", deviation);

    CHECK(filtered_cutoff(0) == 300);
    CHECK(filtered_cutoff(100) == 12000);
    for (int tone = 0; tone <= 100; tone += 25) {
        double hz[2] = { 50, filtered_cutoff(tone) };
        double input[2], output[2];
        spectrum(rate, WHITE, tone, hz, input, 2);
        spectrum(rate, FILTERED, tone, hz, output, 2);
        double loss = 10*log10((output[1]/input[1]) / (output[0]/input[0]));
        CHECK(fabs(loss + 3.01) < 0.25);
        printf("  Filtered at %5.0f Hz: %.2f dB relative to 50 Hz\n", hz[1], loss);
    }
}

static void check_switches(int rate)
{
    Mixer s;
    sound_init_test(&s, (unsigned)rate, 123, BROWN, 40);
    measure(&s, rate*2, BROWN, 40, 100);
    for (int i = 0; i < 100; ++i) {
        /* The first sample after a new selection should still be the one
           that the existing mix would have played, even mid-crossfade. */
        Mixer before = s;
        short a, b;
        int next = (s.a.preset + 1) % SOUND_COUNT;
        sound_render(&before, &a, 1, before.a.preset, 40, 100);
        sound_render(&s, &b, 1, next, 40, 100);
        CHECK(a == b);
        measure(&s, rate/50, next, 40, 100);
    }
    measure(&s, rate/2, WHITE, 40, 100);
    CHECK(!s.a.fading && s.a.weight[WHITE] == 1);
    Mixer before = s;
    measure(&s, rate, WHITE, 40, 100);
    CHECK(s.a.rotor1 == before.a.rotor1 && s.a.pink[0] == before.a.pink[0]);
    CHECK(s.a.lowpass == before.a.lowpass && s.a.swell == before.a.swell);
}

static void verify(int rate)
{
    Mixer s;
    printf("Rate %d Hz\n", rate);
    for (int p = 0; p < SOUND_COUNT; ++p) {
        sound_init_test(&s, (unsigned)rate, 42U, p, 40);
        Stats onset = measure(&s, rate/10, p, 40, 10);
        CHECK(onset.peak < 0.001);
        measure(&s, 2*rate, p, 40, 10);
        Stats start = measure(&s, 8*rate, p, 40, 10);
        measure(&s, rate, p, 40, 100);
        Stats high = measure(&s, 8*rate, p, 40, 100);
        CHECK(start.rms > 0.006 && start.rms < 0.010);
        CHECK(high.rms > 0.043 && high.rms < 0.067);
        measure(&s, 2*rate, p, 0, 10);
        Stats dark = measure(&s, 2*rate, p, 0, 10);
        measure(&s, 2*rate, p, 100, 10);
        Stats bright = measure(&s, 2*rate, p, 100, 10);
        if (p == PINK || p == WHITE) CHECK(fabs(bright.roughness - dark.roughness) < 0.02);
        else CHECK(bright.roughness > dark.roughness * 1.4);
        printf("  Preset %d, RMS at 10 / 100: %.2f / %.2f dBFS, peak %.4f, "
               "roughness %.2f to %.2f\n", p, 20*log10(start.rms),
               20*log10(high.rms), high.peak, dark.roughness, bright.roughness);
    }

    check_spectrum(rate);
    check_switches(rate);
    /* Stress rapid changes and check that control updates are gradual. */
    sound_init_test(&s, (unsigned)rate, 0, 0, 40);
    measure(&s, 4*rate, 0, 40, 0);
    Stats rise = measure(&s, rate/100, 1, 100, 100);
    CHECK(rise.peak < 0.01);
    for (int i = 0; i < 300; ++i)
        measure(&s, rate/50, i%SOUND_COUNT, i%2 ? 100 : 0, i%5 ? 100 : 20);
    measure(&s, rate/25, 1, 50, 0);
    CHECK(measure(&s, rate, 2, 100, 0).peak == 0);
    CHECK(measure(&s, rate, 0, 0, -1).peak == 0);
}

int main(void)
{
    verify(48000);
    verify(44100);
    printf("%d failures. Mixer state: %zu bytes.\n", failures, sizeof(Mixer));
    return failures ? 1 : 0;
}
