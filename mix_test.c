/* Silent mixer tests. Pass --long to generate an additional 24 hours
   of PCM in memory, one block at a time, without opening an audio device. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { \
    fprintf(stderr, "Check failed at line %d: %s\n", __LINE__, #x); exit(1); \
} } while (0)

#define DRIFT_CHECK_SAMPLE(y) CHECK(isfinite(y))
#include "mixer.h"

enum { BLOCK = 768, SEED = 123123 };
static int peak;
static unsigned cases;

static void render(Mixer *s, const Mix *m, short *pcm, int n)
{
    mixer_render(s, pcm, n, m);
    for (int i = 0; i < n; ++i) {
        int a = abs(pcm[i]);
        if (a > peak) peak = a;
    }
    CHECK(peak < 0.215 * 32768);
}

static void advance(Mixer *s, const Mix *m, unsigned n)
{
    short pcm[BLOCK];
    while (n) {
        unsigned length = n > BLOCK ? BLOCK : n;
        render(s, m, pcm, (int)length);
        n -= length;
    }
}

static void silence(Mixer *s, const Mix *m)
{
    short pcm[BLOCK];
    render(s, m, pcm, BLOCK);
    for (int i = 0; i < BLOCK; ++i) CHECK(!pcm[i]);
}

/* Bypass only the intro and master ramp for the large steady-state matrix.
   Separate tests below cover both sample by sample. */
static void settled(Mixer *s, const Mix *m, unsigned rate)
{
    mixer_init(s, rate, SEED, m);
    mix_controls(s, m);
    s->age = s->intro;
    s->level = s->target;
    s->remaining = 0;
}

static void matrix_case(unsigned rate, Mix m)
{
    short left[BLOCK], right[BLOCK], mix[BLOCK];
    Mixer s;
    m.balance = 0;
    settled(&s, &m, rate);
    render(&s, &m, left, BLOCK);
    /* Derive B independently using the primary path and B's seed.
       Identical selections must instead give A with its original tone. */
    Mix solo = m;
    if (m.preset != m.second) {
        solo.preset = m.second;
        solo.tone = m.tone2;
    }
    settled(&s, &solo, rate);
    if (m.preset != m.second) s.a.rng = s.b.rng;
    render(&s, &solo, right, BLOCK);
    for (int b = 0; b <= 100; b += 25) {
        m.balance = b;
        settled(&s, &m, rate);
        render(&s, &m, mix, BLOCK);
        ++cases;
        int nonzero = 0;
        for (int i = 0; i < BLOCK; ++i) {
            nonzero |= mix[i] != 0;
            if (!b || m.preset == m.second) CHECK(mix[i] == left[i]);
            if (b == 100) CHECK(mix[i] == right[i]);
            /* Below the soft knee, allow one quantization step per source. */
            if (abs(left[i]) < 4914 && abs(right[i]) < 4914) {
                int expected = (100-b)*left[i] + b*right[i];
                CHECK(abs(100*mix[i] - expected) <= 200);
            }
        }
        CHECK(nonzero == (m.level > 0));
    }
}

static void matrix(unsigned rate, int sensitive)
{
    const int tones[] = {0, 40, 100};
    const int levels[] = {0, 4, 20, 40, 80, 200};
    Mix m = default_mix();
    m.sensitive = sensitive;
    for (int a = 0; a < SOUND_COUNT; ++a)
    for (int b = 0; b < SOUND_COUNT; ++b)
    for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j)
    for (int k = 0; k < 6; ++k) {
        m.preset = a; m.second = b;
        m.tone = tones[i]; m.tone2 = tones[j];
        m.level = levels[k];
        matrix_case(rate, m);
    }
}

static void envelopes(unsigned rate, int sensitive)
{
    Mix m = default_mix();
    m.sensitive = sensitive;
    m.level = 5;
    m.balance = 25;
    Mixer s, ref;
    mixer_init(&s, rate, SEED, &m);
    unsigned duration = (sensitive ? 8u : 2u) * rate;
    CHECK(s.intro == duration);
    ref = s;
    ref.age = duration;
    short a[BLOCK], b[BLOCK];
    for (unsigned i = 0; i < duration; ) {
        int n = duration-i < BLOCK ? (int)(duration-i) : BLOCK;
        render(&s, &m, a, n);
        render(&ref, &m, b, n);
        for (int j = 0; j < n; ++j, ++i) {
            double t = (double)i/duration;
            CHECK(fabs(a[j] - b[j]*t*t*(3-2*t)) < 1.1);
        }
    }
    CHECK(s.age == duration);
    render(&s, &m, a, BLOCK);
    render(&ref, &m, b, BLOCK);
    CHECK(!memcmp(a, b, sizeof a));

    /* All 201 half-percentage settings are monotonic. The rise and fall
       times are independent of intro duration. */
    float previous = -1;
    for (int k = 0; k <= 200; ++k) {
        m.level = k;
        mix_controls(&s, &m);
        CHECK(s.target > previous);
        previous = s.target;
    }
    unsigned up = rate*450/1000;
    advance(&s, &m, up-1);
    CHECK(s.remaining == 1);
    advance(&s, &m, 1);
    CHECK(s.level == s.target && !s.remaining);
    m.level = 1;
    advance(&s, &m, rate/10);
    CHECK(s.level == s.target && s.level > 0);
    m.level = 0;
    advance(&s, &m, rate/25);
    CHECK(!s.remaining && s.level == 0);
    silence(&s, &m);
}

static void transitions(unsigned rate, int sensitive)
{
    Mix m = default_mix(), old;
    m.sensitive = sensitive;
    m.balance = 30;
    m.level = 200;
    Mixer s;
    settled(&s, &m, rate);
    unsigned fade = sensitive ? 3*rate : rate*350/1000;
    short a, b;
    for (int k = 0; k < 100; ++k) {
        old = m;
        Mixer ref = s;
        m.preset = (m.preset + 3) % SOUND_COUNT;
        m.second = (m.second + 3) % SOUND_COUNT;
        m.balance = k%2 ? 80 : 20;
        m.motion = k%4;
        if (k < 30) m.trim[k%SOUND_COUNT] = k%2 ? 50 : 100;
        render(&ref, &old, &a, 1);
        render(&s, &m, &b, 1);
        CHECK(a == b);
        if (k != 99) advance(&s, &m, 1u + (unsigned)k*11u);
    }
    advance(&s, &m, fade-2);
    CHECK(s.a.fading == 1 && s.b.fading == 1);
    CHECK(s.ramp[MIX_BALANCE].left == 1 && s.ramp[MIX_DEPTH].left == 1);
    advance(&s, &m, 1);
    CHECK(!s.a.fading && !s.b.fading && !s.changing);
    CHECK(s.a.weight[m.preset] == 1 && s.b.weight[m.second] == 1);
    CHECK(s.value[MIX_BALANCE] == sound_unit(m.balance));
    CHECK(s.value[MIX_DEPTH] == 1.5f);
    m.balance = 0;
    advance(&s, &m, fade);
    CHECK(!s.changing && s.value[MIX_BALANCE] == 0);
    m.trim[m.preset] = 0;
    advance(&s, &m, rate/25);
    silence(&s, &m);
    m.trim[m.preset] = 100;
    advance(&s, &m, rate*450/1000);
    CHECK(s.value[m.preset] == 1 && !s.changing);
}

/* Confirm master mute during a crossfade and trim changes underneath
   both layers. The intro duration belongs to the original Start action. */
static void interrupt_mute(unsigned rate, int sensitive)
{
    Mix m = default_mix();
    m.sensitive = sensitive;
    m.level = 200;
    m.balance = 50;
    Mixer s;
    mixer_init(&s, rate, SEED, &m);
    unsigned intro = s.intro;
    advance(&s, &m, rate);
    m.sensitive = !sensitive;
    m.preset = OCEAN;
    m.second = FAN;
    m.balance = 80;
    m.trim[OCEAN] = 31;
    m.trim[FAN] = 72;
    advance(&s, &m, rate/20);
    m.level = 0;
    advance(&s, &m, rate/25);
    CHECK(s.level == 0 && s.intro == intro && s.a.fading && s.b.fading);
    silence(&s, &m);
    m.level = 50;
    advance(&s, &m, rate);
    m.trim[OCEAN] = m.trim[FAN] = m.trim[BROWN] = m.trim[RAIN] = 0;
    advance(&s, &m, rate/25);
    CHECK(s.level > 0);
    silence(&s, &m);
}

/* Compare with an uninterrupted solo stream. Muted edits and a visit
   to the middle of the slider cannot disturb the audible generator. */
static void continuity(unsigned rate, int sensitive, int side)
{
    Mix m = default_mix();
    m.level = 121;
    m.sensitive = sensitive;
    m.preset = OCEAN; m.second = PINK;
    m.balance = side;
    Mixer s;
    settled(&s, &m, rate);
    advance(&s, &m, rate/2);
    Mixer ref = s;
    Mix original = m;
    short a[BLOCK], b[BLOCK];
    for (int k = 0; k < 50; ++k) {
        int p = k%2 ? RAIN : FAN;
        if (side) { m.preset = p; m.tone = k; }
        else { m.second = p; m.tone2 = k; }
        m.trim[p] = k;
        render(&s, &m, a, BLOCK);
        render(&ref, &original, b, BLOCK);
        CHECK(!memcmp(a, b, sizeof a));
    }
    CHECK(side ? s.a.rng == ref.a.rng : s.b.rng == ref.b.rng);
    unsigned fade = sensitive ? 3*rate : rate*350/1000;
    m.balance = 50;
    advance(&s, &m, fade);
    m.balance = side;
    advance(&s, &m, fade);
    advance(&ref, &original, fade*2);
    render(&s, &m, a, BLOCK);
    render(&ref, &original, b, BLOCK);
    CHECK(!memcmp(a, b, sizeof a));
}

static void movement(unsigned rate)
{
    Mix m = default_mix();
    m.preset = OCEAN;
    m.level = 20;
    Mixer layer[4];
    short pcm[4][BLOCK];
    /* Give every depth the same excitation. Natural minus Still is the
       modulation signal. Gentle is half of that, Deep is 1.5 times it. */
    for (int i = 0; i < 4; ++i) {
        m.motion = i;
        settled(&layer[i], &m, rate);
    }
    int cycles = 0;
    for (unsigned k = 0; k < 24*rate; k += BLOCK) {
        float previous = layer[0].a.swellStep;
        for (int i = 0; i < 4; ++i) {
            m.motion = i;
            render(&layer[i], &m, pcm[i], BLOCK);
            CHECK(layer[i].a.swell == layer[0].a.swell);
        }
        if (previous > 0 && layer[0].a.swellStep < 0) ++cycles;
        for (int j = 0; j < BLOCK; ++j) {
            CHECK(abs(2*pcm[1][j] - pcm[0][j] - pcm[2][j]) <= 2);
            CHECK(abs(2*pcm[3][j] + pcm[0][j] - 3*pcm[2][j]) <= 3);
        }
    }
    CHECK(cycles >= 2);
}

/* Force coherent input noise. Downward trims still precede mixing,
   and the combined result has only one limiter and one quantization. */
static void correlated(unsigned rate)
{
    Mix m = default_mix();
    m.preset = WHITE; m.second = PINK;
    m.level = 200; m.balance = 75;
    m.trim[WHITE] = 75; m.trim[PINK] = 90;
    Mixer s;
    settled(&s, &m, rate);
    s.b.rng = s.a.rng;
    Sound left = s.a, right = s.b;
    short pcm[BLOCK];
    int rounded = 0;
    for (int i = 0; i < 300; ++i) {
        render(&s, &m, pcm, BLOCK);
        for (int j = 0; j < BLOCK; ++j) {
            float x = sound_voice(&left, WHITE, noise_input(&left));
            float y = sound_voice(&right, PINK, noise_input(&right));
            float z = (x*0.75f*0.25f + y*sound_unit(90)*0.75f)*s.level;
            CHECK(pcm[j] == sound_pcm(z));
            if (fabsf(z) > 0.15f) ++rounded;
        }
    }
    CHECK(rounded > 0);
}

/* Fragmenting a callback without changing its controls cannot change
   the waveform, including where a transition ends inside a block. */
static void fragments(unsigned rate, int sensitive)
{
    Mix m = default_mix();
    m.sensitive = sensitive;
    Mixer a, b;
    mixer_init(&a, rate, SEED, &m);
    b = a;
    short x[BLOCK], y[BLOCK];
    for (int i = 0; i < 2200; ++i) {
        if (i%310 == 0 || i%310 == 1) {
            m.preset = (m.preset + 1) % SOUND_COUNT;
            m.second = (m.second + 3) % SOUND_COUNT;
            m.balance = ((i/310)%3)*50;
            m.level = (i*13)%201;
            m.tone = i%101; m.tone2 = 100-m.tone;
            m.motion = i%4;
            m.trim[OCEAN] = (i*7)%101;
        }
        int n = 1 + i%(BLOCK-1);
        render(&a, &m, x, BLOCK);
        render(&b, &m, y, n);
        render(&b, &m, y+n, BLOCK-n);
        CHECK(!memcmp(x, y, sizeof x));
    }
}

static void day(void)
{
    Mix m = default_mix();
    Mixer s;
    const unsigned rate = 48000;
    unsigned long long frames = 24ull*3600*rate;
    mixer_init(&s, rate, SEED, &m);
    short pcm[BLOCK];
    unsigned checksum = 0;
    int high = 0;
    for (unsigned k = 0; k < frames/BLOCK; ++k) {
        /* Every 16 s interrupt one transition after a single block. */
        if (k%1000 < 2) {
            unsigned j = 2*(k/1000) + k%1000;
            m.preset = (int)(j%7); m.second = (int)((j/7)%7);
            m.tone = (int)(j%101); m.tone2 = 100-m.tone;
            m.motion = (int)((j/2)%4); m.balance = (int)(j%5)*25;
            m.level = (int)(j%201); m.sensitive = (int)((j/8)%2);
            m.trim[j%7] = 60 + (int)(j%41);
        }
        render(&s, &m, pcm, BLOCK);
        checksum = (checksum ^ (unsigned short)pcm[k%BLOCK])*16777619u;
        if (s.level > 0.05f) ++high;
    }
    CHECK(high > 0 && checksum != 0);
    printf("PASS 24 h at %u Hz: %llu samples, %llu blocks, checksum %08x\n",
        rate, frames, frames/BLOCK, checksum);
}

int main(int argc, char **argv)
{
    for (unsigned rate = 44100; rate <= 48000; rate += 3900) {
        movement(rate);
        correlated(rate);
        for (int sensitive = 0; sensitive <= 1; ++sensitive) {
            matrix(rate, sensitive);
            envelopes(rate, sensitive);
            transitions(rate, sensitive);
            interrupt_mute(rate, sensitive);
            continuity(rate, sensitive, 0);
            continuity(rate, sensitive, 100);
            fragments(rate, sensitive);
        }
        printf("PASS %u Hz: both modes, envelopes, motion, phase, trims, transitions\n", rate);
    }
    printf("PASS %u matrix cases. Mixer %zu bytes.\n", cases, sizeof(Mixer));
    if (argc == 2 && !strcmp(argv[1], "--long")) day();
    printf("Peak absolute PCM %d / 32768 (%.5f full scale).\n", peak, peak/32768.0);
    return 0;
}
