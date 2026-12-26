/* Offline mono DSP comparison. No player, sound device, files, or settings.
   Compile this source with /DBENCH_V12 /Ipath-to-v1.2 for the reference
   and with no extra flags for this version. Use the same release flags. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef BENCH_V12
#include <sound.h>
typedef Sound Engine;
#else
#include "mixer.h"
typedef Mixer Engine;
#endif

static const char *const names[SOUND_COUNT] = {
    "Brown", "Rain", "Ocean", "White", "Pink", "Fan", "Filtered"
};
enum { RATE = 48000, FRAMES = 768, TONE = 40, LEVEL = 10,
       WARMUP_SEC = 30, SECONDS = 300, PASSES = 3 };
_Static_assert(SECONDS * RATE % FRAMES == 0, "Use whole render blocks");

/* No per-sample checksum overhead. A separate call reads a rotating
   sample of every block so the compiler must materialize the PCM. */
__declspec(noinline) static unsigned consume(const short *pcm, int block, unsigned hash)
{
    return (hash ^ (unsigned short)pcm[block % FRAMES]) * 16777619u;
}

static unsigned render(Engine *s, short *pcm, int p, int second, int seconds)
{
    unsigned hash = 2166136261u;
    int blocks = seconds * RATE / FRAMES;
#ifndef BENCH_V12
    Mix m = default_mix();
    m.preset = p;
    m.level = LEVEL*2;
    m.tone = m.tone2 = TONE;
    m.sensitive = second >= SOUND_COUNT;
    m.balance = second < 0 || (second > SOUND_COUNT && p == BROWN) ? 0 : 50;
    m.second = second >= 0 && second < SOUND_COUNT ? second : RAIN;
#else
    (void)second;
#endif
    for (int b = 0; b < blocks; ++b) {
#ifdef BENCH_V12
        sound_render(s, pcm, FRAMES, p, TONE, LEVEL);
#else
        /* Make another selection just before a Sensitive transition ends. */
        if (second > SOUND_COUNT && b%187 == 0) {
            int flip = (b/187)%2;
            m.preset = flip ? FAN : PINK;
            m.second = flip && p == OCEAN ? FILTERED : OCEAN;
        }
        /* Sustained interruption of both three-second crossfades.
           Change sounds every 8 blocks (128 ms), never opening a device. */
        if (second == SOUND_COUNT && b%8 == 0) {
            int k = b/8;
            m.preset = k%SOUND_COUNT;
            m.second = (k+2)%SOUND_COUNT;
            m.tone = k%101; m.tone2 = 100-m.tone;
            m.balance = k%2 ? 25 : 75;
            m.motion = k%4;
        }
        mixer_render(s, pcm, FRAMES, &m);
#endif
        hash = consume(pcm, b, hash);
    }
    return hash;
}

static uint64_t ticks(FILETIME t)
{
    return ((uint64_t)t.dwHighDateTime << 32) | t.dwLowDateTime;
}

/* GetThreadTimes is cumulative CPU time, in units of 100 ns. Its effective
   precision depends on Windows. Pool the passes to reduce rounding noise. */
static uint64_t cpu_ticks(void)
{
    FILETIME start, end, kernel, user;
    if (!GetThreadTimes(GetCurrentThread(), &start, &end, &kernel, &user)) exit(1);
    return ticks(kernel) + ticks(user);
}

static void measure(LARGE_INTEGER freq, DWORD logical, int p, int second)
{
    Engine s;
    short pcm[FRAMES];
#ifdef BENCH_V12
    sound_init(&s, RATE, 0x5eeda11u, p, TONE);
#else
    Mix m = default_mix();
    m.preset = p;
    m.second = second >= 0 && second < SOUND_COUNT ? second : RAIN;
    m.sensitive = second >= SOUND_COUNT;
    m.balance = second < 0 || (second > SOUND_COUNT && p == BROWN) ? 0 : 50;
    m.level = LEVEL*2;
    mixer_init(&s, RATE, 0x5eeda11u, &m);
#endif
    unsigned hash = render(&s, pcm, p, second, WARMUP_SEC);
    double wall[PASSES];
    uint64_t begin = cpu_ticks();
    for (int j = 0; j < PASSES; ++j) {
        LARGE_INTEGER a, b;
        QueryPerformanceCounter(&a);
        hash ^= render(&s, pcm, p, second, SECONDS);
        QueryPerformanceCounter(&b);
        wall[j] = 1000.0 * (double)(b.QuadPart - a.QuadPart) /
                  ((double)freq.QuadPart * SECONDS);
    }
    double ms = (double)(cpu_ticks() - begin) / (10000.0 * SECONDS * PASSES);
    char label[40];
    if (second > SOUND_COUNT) snprintf(label,sizeof label,"%s",
        p == BROWN ? "Solo change" : p == RAIN ? "One of pair" : "Both in pair");
    else if (second == SOUND_COUNT) snprintf(label, sizeof label, "Interrupted");
    else if (second >= 0) snprintf(label, sizeof label, "%s + %s", names[p], names[second]);
    else snprintf(label, sizeof label, "%s", names[p]);
    printf("%-19s  %8.4f  %9.5f  %8.5f ", label, ms, ms / 10, ms / (10 * logical));
    for (int j = 0; j < PASSES; ++j) printf("  %8.4f", wall[j]);
    printf("    %08x\n", hash);
}

int main(void)
{
    LARGE_INTEGER freq;
    DWORD logical = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    if (!logical || !QueryPerformanceFrequency(&freq)) return 1;
    /* Keep this process's only thread on the same CPU across both builds
       when comparing hybrid processors. The setting dies with the thread. */
#ifdef BENCH_CPU
    if (!SetThreadAffinityMask(GetCurrentThread(), (DWORD_PTR)1 << BENCH_CPU)) {
        fputs("Requested logical processor unavailable.\n", stderr);
        return 1;
    }
    printf("Benchmark thread pinned to logical CPU %d\n", BENCH_CPU);
#endif
    printf("48 kHz mono, %d frames/block, tone=%d level=%d, %dx%ds per preset\n",
           FRAMES, TONE, LEVEL, PASSES, SECONDS);
    printf("Logical CPUs=%lu, Engine=%zu bytes, scratch PCM=%zu bytes\n",
           logical, sizeof(Engine), FRAMES * sizeof(short));
    puts("Sound                CPU ms/s   one CPU%   total%    wall ms/s by pass             checksum");
    for (int p = 0; p < SOUND_COUNT; ++p) measure(freq, logical, p, -1);
#ifndef BENCH_V12
    for (int p = 0; p < SOUND_COUNT; ++p)
        for (int q = p+1; q < SOUND_COUNT; ++q) measure(freq, logical, p, q);
    for (int p=0; p<=OCEAN; ++p) measure(freq, logical, p, SOUND_COUNT+1);
    measure(freq, logical, BROWN, SOUND_COUNT);
#endif
    return 0;
}
