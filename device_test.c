/* Compile ONLY this file with user32.lib, without winmm.lib. These six
   substitutes exercise the production queue and worker without a device.
   Pass --endurance separately for eight accelerated hours of playback. */
#include <windows.h>
#include <mmsystem.h>
#include <psapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mixer.h"
#ifdef QUIET_TEST
#error This test needs the actual queue code, not the clock-only backend.
#endif

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"device_test line %d: %s\n", \
                     __LINE__,#x); exit(1); } } while (0)

static MMRESULT open_device(HWAVEOUT *,const WAVEFORMATEX *,HANDLE,DWORD);
static MMRESULT prepare(WAVEHDR *);
static MMRESULT write_packet(WAVEHDR *);
static MMRESULT reset_device(void);
static MMRESULT unprepare(WAVEHDR *);
static MMRESULT close_device(void);
static BOOL notify(HWND,UINT,WPARAM,LPARAM);
static void capture(const short *,int,const Mix *);
static ULONGLONG test_clock(void);

#define waveOutOpen(d,id,f,cb,u,flags) open_device(d,f,(HANDLE)(cb),flags)
#define waveOutPrepareHeader(d,h,n) prepare(h)
#define waveOutWrite(d,h,n) write_packet(h)
#define waveOutReset(d) reset_device()
#define waveOutUnprepareHeader(d,h,n) unprepare(h)
#define waveOutClose(d) close_device()
#define PostMessageW notify
#define GetTickCount64 test_clock
#define mixer_init(s,r,seed,m) mixer_init(s,r,0x5eed42u,m)
#define mixer_render(s,b,n,m) (mixer_render(s,b,n,m), capture(b,n,m))
#include "player.c"
#undef PostMessageW
#undef GetTickCount64
#undef mixer_init

enum {
    NORMAL, EXPIRED, BURST, IMMEDIATE, RACE, FAIL_OPEN, FAIL_PREPARE, FAIL_WRITE,
    FAIL_TAIL, FAIL_RESET, FAIL_UNPREPARE, FAIL_CLOSE, CANNOT_CLOSE,
    STALL_QUEUE, STALL_TAIL, BLOCK_OPEN, BLOCK_WRITE, BLOCK_CLOSE,
    BLOCK_NOTIFY, FULL_MESSAGES, ENDURANCE
};
static const Mix a = {FILTERED,18,OCEAN,70,36,60,0,3,{74,81,82,83,84,85,86}};
static const Mix b = {PINK,81,FAN,22,71,8,1,0,{64,51,52,53,54,55,56}};
static HWND owner;
static HANDLE full, entered, resume, released;
static struct {
    int fault, opens, prepared, writes, tails, resets, unprepared, closes;
    int retries, notifications, seen[2];
    int returned, minute_peak;
    HANDLE ready;
    WAVEHDR *packet[QUEUE+1];
    short original[FRAMES];
} dev;

enum { PER_MINUTE = 60000/BLOCK_MS, MINUTES = 8*60, BLOCKS = PER_MINUTE*MINUTES };
static const ULONGLONG origin_ms = 5000000000ull;
static ULONGLONG test_clock(void) {
    return dev.fault == ENDURANCE ? origin_ms + dev.returned*BLOCK_MS : GetTickCount64();
}

static void await_event(HANDLE e) {
    CHECK(WaitForSingleObject(e,4000) == WAIT_OBJECT_0);
}

/* A synchronous Stop or Finish would deadlock here. The test thread
   releases this gate only after the UI-side call has returned. */
static void block_driver(void) {
    CHECK(SetEvent(entered));
    await_event(resume);
    CHECK(SetEvent(released));
}

static BOOL notify(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    CHECK(w == owner && msg == WM_PLAYER_DONE);
    if (dev.fault == FULL_MESSAGES && dev.retries++ < 2) {
        SetLastError(ERROR_NOT_ENOUGH_QUOTA);
        return FALSE;
    }
    CHECK(++dev.notifications == 1);
    BOOL held = dev.fault == BLOCK_NOTIFY;
    BOOL sent = PostMessageW(w,msg,wp,lp);
    if (held) block_driver();
    return sent;
}

static void capture(const short *pcm, int n, const Mix *m) {
    CHECK(n == FRAMES);
    if (dev.fault == ENDURANCE) return; /* Check the final submitted PCM instead. */
    if (dev.fault == RACE) {
        int which = memcmp(m,&a,sizeof(a)) != 0;
        CHECK(!which || !memcmp(m,&b,sizeof(b)));
        if (++dev.seen[which] == 1 && which) CHECK(SetEvent(released));
    }
    for (int i=0; i<n; ++i) CHECK(abs(pcm[i]) <= 7208);
    memcpy(dev.original,pcm,sizeof(dev.original));
}

static MMRESULT open_device(HWAVEOUT *out, const WAVEFORMATEX *f, HANDLE ready, DWORD flags) {
    CHECK(++dev.opens == 1 && ready && flags == CALLBACK_EVENT);
    CHECK(f->wFormatTag == WAVE_FORMAT_PCM && f->nSamplesPerSec == 48000);
    CHECK(f->nChannels == 1 && f->wBitsPerSample == 16 && f->nBlockAlign == 2);
    if (dev.fault == FAIL_OPEN) return MMSYSERR_ERROR;
    if (dev.fault == BLOCK_OPEN) block_driver();
    dev.ready = ready;
    *out = (HWAVEOUT)&dev;
    return 0;
}

static MMRESULT prepare(WAVEHDR *h) {
    if (dev.fault == FAIL_PREPARE && dev.prepared == 2) return MMSYSERR_ERROR;
    CHECK(dev.prepared <= TAIL && h->lpData && h->dwBufferLength == FRAMES*2);
    dev.packet[dev.prepared++] = h;
    h->dwFlags = WHDR_PREPARED;
    return 0;
}

/* Return exactly one 16 ms packet at a time, oldest first. The worker
   runs unmodified. Only mock packet completion advances its virtual clock.
   Pause at each simulated minute to update the mix from the UI thread. */
static void complete_packet(void) {
    WAVEHDR *h = dev.packet[dev.returned % QUEUE];
    CHECK(h->dwFlags & WHDR_INQUEUE);
    h->dwFlags = WHDR_PREPARED | WHDR_DONE;
    ++dev.returned;
    CHECK(SetEvent(dev.ready));
}

static MMRESULT timed_packet(WAVEHDR *h) {
    const short *pcm = (const short *)h->lpData;
    int peak = 0;
    for (int i=0; i<FRAMES; ++i) peak = max(peak,abs(pcm[i]));
    CHECK(peak <= 7208);
    if (h == dev.packet[TAIL]) {
        CHECK(!peak && dev.writes == BLOCKS && ++dev.tails == 1);
        while (dev.returned < dev.writes) complete_packet();
        h->dwFlags = WHDR_PREPARED | WHDR_DONE;
        return 0;
    }
    CHECK(h == dev.packet[dev.writes % QUEUE]);
    h->dwFlags = WHDR_PREPARED | WHDR_INQUEUE;
    dev.minute_peak = max(peak,dev.minute_peak);
    ++dev.writes;
    CHECK(dev.writes <= BLOCKS && dev.writes-dev.returned <= QUEUE);
    if (dev.writes % PER_MINUTE == 0) {
        CHECK(SetEvent(full));
        await_event(resume);
    }
    if (dev.writes < BLOCKS && dev.writes >= QUEUE) complete_packet();
    return 0;
}

static MMRESULT write_packet(WAVEHDR *h) {
    CHECK(h->dwFlags & WHDR_PREPARED);
    CHECK(!(h->dwFlags & WHDR_INQUEUE));
    if (dev.fault == ENDURANCE) return timed_packet(h);
    if (h == dev.packet[TAIL]) {
        const short *pcm = (const short *)h->lpData;
        int active = 0;
        for (int i=0; i<FRAMES; ++i) {
            CHECK(pcm[i] == (dev.fault == EXPIRED ? 0 :
                               dev.original[i] * (FRAMES-1-i) / FRAMES));
            active |= pcm[i] != 0;
        }
        CHECK((active || dev.fault != NORMAL) && pcm[FRAMES-1] == 0);
        CHECK(++dev.tails == 1);
        if (dev.fault == STALL_TAIL) h->dwFlags |= WHDR_INQUEUE;
        return dev.fault == FAIL_TAIL ? MMSYSERR_ERROR : 0;
    }
    CHECK(h == dev.packet[dev.writes % QUEUE]);
    if (dev.fault == EXPIRED && dev.writes >= QUEUE+148) {
        const short *pcm = (const short *)h->lpData;
        int source_active = 0;
        for (int i=0; i<FRAMES; ++i) {
            source_active |= dev.original[i] != 0;
            CHECK(!pcm[i]);
        }
        CHECK(source_active);
    }
    if (dev.fault == FAIL_WRITE && dev.writes == 2) return MMSYSERR_ERROR;
    if (dev.fault == BLOCK_WRITE) block_driver();
    ++dev.writes;
    if (dev.fault == RACE) {
        h->dwFlags = WHDR_PREPARED | WHDR_DONE;
        if (dev.writes == 1) CHECK(SetEvent(full));
        if (dev.writes == 2500) CHECK(SetEvent(entered));
    } else {
        h->dwFlags = WHDR_PREPARED | WHDR_INQUEUE;
        if (dev.writes >= QUEUE) CHECK(SetEvent(full));
    }
    return 0;
}

static MMRESULT reset_device(void) {
    if (++dev.resets == 1 && dev.fault == FAIL_RESET) return MMSYSERR_ERROR;
    for (int i=dev.unprepared; i<dev.prepared; ++i) dev.packet[i]->dwFlags = WHDR_PREPARED;
    return 0;
}

static MMRESULT unprepare(WAVEHDR *h) {
    CHECK(dev.resets && h == dev.packet[dev.unprepared] && h->dwFlags == WHDR_PREPARED);
    if (dev.fault == FAIL_UNPREPARE && dev.resets == 1) return WAVERR_STILLPLAYING;
    h->dwFlags = 0;
    ++dev.unprepared;
    return 0;
}

static MMRESULT close_device(void) {
    CHECK(dev.prepared == dev.unprepared);
    if (dev.fault == BLOCK_CLOSE) block_driver();
    ++dev.closes;
    if (dev.fault == CANNOT_CLOSE || (dev.fault == FAIL_CLOSE && dev.closes == 1))
        return WAVERR_STILLPLAYING;
    return 0;
}

static void race_settings(void) {
    await_event(full);       /* A has reached the mixer. */
    player_change(&b);
    await_event(released);   /* B has reached the mixer. */
    ULONGLONG start = GetTickCount64();
    do {
        for (int i=0; i<100; ++i) player_change(i & 1 ? &a : &b);
        CHECK(GetTickCount64()-start < 4000);
    } while (WaitForSingleObject(entered,0) == WAIT_TIMEOUT);
}

static void cycle(int fault) {
    MSG msg;
    ResetEvent(full);
    ResetEvent(entered);
    ResetEvent(resume);
    ResetEvent(released);
    memset(&dev,0,sizeof(dev));
    dev.fault = fault;
    CHECK(!player_busy() && player_start(owner,&a));
    CHECK(player_busy() && !player_start(owner,&b));
    SleepTimer timer;
    settings(&timer);
    CHECK(!timer.deadline && !timer.fade_ms);
    if (fault == NORMAL || fault == EXPIRED) {
        /* Return 150 packets in FIFO order. Stop with a full queue. */
        for (int i=0; i<=150; ++i) {
            await_event(full);
            CHECK(dev.writes == QUEUE+i);
            if (i==150) break;
            if (fault == EXPIRED && i == 148) player_timer(1,900000);
            Mix m = a;
            m.preset = (i/20)%SOUND_COUNT;
            player_change(&m);
            dev.packet[i%QUEUE]->dwFlags = WHDR_PREPARED | WHDR_DONE;
            CHECK(SetEvent(dev.ready));
        }
    } else if (fault == RACE) race_settings();
    else if (fault == BLOCK_OPEN || fault == BLOCK_WRITE) await_event(entered);
    else if (fault != IMMEDIATE && fault != FAIL_OPEN && fault != FAIL_PREPARE &&
             fault != FAIL_WRITE) await_event(full);

    if (fault != FAIL_OPEN && fault != FAIL_PREPARE && fault != FAIL_WRITE &&
        fault != STALL_QUEUE) {
        player_stop();
        player_stop();
        CHECK(player_busy() && !player_start(owner,&b));
        if (fault == BLOCK_CLOSE) await_event(entered);
        if (fault == BLOCK_OPEN || fault == BLOCK_WRITE || fault == BLOCK_CLOSE) {
            CHECK(WaitForSingleObject(worker,0) == WAIT_TIMEOUT);
            CHECK(SetEvent(resume));
        }
    }
    if (fault == BLOCK_NOTIFY) await_event(entered);
    else await_event(worker);
    CHECK(PeekMessageW(&msg,owner,WM_PLAYER_DONE,WM_PLAYER_DONE,PM_REMOVE));
    CHECK(player_busy() && !player_start(owner,&b));
    BOOL expect_error = fault >= FAIL_OPEN && fault <= STALL_TAIL;
    CHECK(player_finish() == !expect_error);
    if (fault == BLOCK_NOTIFY) {
        CHECK(SetEvent(resume));
        await_event(released);
    }
    CHECK(!player_busy() && !stop_event && dev.notifications == 1);
    CHECK(!PeekMessageW(&msg,owner,WM_PLAYER_DONE,WM_PLAYER_DONE,PM_REMOVE));
    CHECK(dev.prepared == dev.unprepared);
    CHECK(!dev.opens || fault == FAIL_OPEN || (dev.resets && dev.closes));
    if (fault == BLOCK_OPEN) CHECK(!dev.writes);
    if (fault == FAIL_PREPARE) CHECK(dev.prepared == 2);
    if (fault == FAIL_WRITE) CHECK(dev.writes == 2);
    if (fault == STALL_QUEUE) CHECK(!dev.tails);
    if (fault == NORMAL || fault == BURST) CHECK(dev.tails == 1);
    if (fault == RACE) CHECK(dev.seen[0] && dev.seen[1] && dev.writes >= 2500);
}

/* Inject a 64-bit clock and a fade starting five ms into a queued block.
   Check every sample, including both edges and the zero after expiration. */
static void check_fade(unsigned ms) {
    const ULONGLONG origin = 5000000000ull;
    const int prefix = 5 * (RATE/1000);
    const int length = (int)ms * (RATE/1000);
    SleepTimer timer = {origin + ms + 5, ms};
    short pcm[FRAMES];
    int last = 7200;
    double gain = 1;
    for (int offset=-FRAMES; offset < prefix+length+FRAMES; offset+=FRAMES) {
        ULONGLONG now = origin - 2*BLOCK_MS + offset/(RATE/1000);
        for (int i=0; i<FRAMES; ++i) pcm[i] = (i&1) ? -7200 : 7200;
        gain = sleep_envelope(pcm,timer,now,2,gain,FALSE);
        CHECK(gain >= 0 && gain <= 1);
        for (int i=0; i<FRAMES; ++i) {
            int value = (i&1) ? -pcm[i] : pcm[i];
            int pos = offset+i-prefix;
            CHECK(last >= value && last-value <= 1);
            if (pos <= 0) CHECK(value == 7200);
            else if (pos >= length) CHECK(!value);
            else if (pos % (length/10) == 0) CHECK(value == 7200-720*(pos/(length/10)));
            last = value;
        }
    }
    CHECK(gain == 0 && last == 0);
}

static void check_quiet_timer(void) {
    Mix m = default_mix();
    Mixer s;
    short pcm[FRAMES];
    mixer_init(&s,RATE,123,&m);
    for (int i=0; i<600; ++i) mixer_render(&s,pcm,FRAMES,&m);
    /* Last 5% of a 15-minute fade. Rounding the master to half-percent
       units would already have erased all of this two-percent signal. */
    SleepTimer t = {1000000,900000};
    double gain = sleep_envelope(pcm,t,955000,0,0.05,FALSE);
    int active = 0;
    for (int i=0; i<FRAMES; ++i) active += pcm[i] != 0;
    CHECK(m.level == 4 && active > 50 && gain > 0 && gain < 0.05);
    t.deadline = 0;
    CHECK(sleep_envelope(pcm,t,955016,0,gain,TRUE) == gain);
    int last = 0;
    for (int block=0; block<30; ++block) {
        for (int i=0; i<FRAMES; ++i) pcm[i] = 7200;
        gain = sleep_envelope(pcm,t,955016,0,gain,FALSE);
        for (int i=0; i<FRAMES; ++i) {
            CHECK(pcm[i] >= last && (!last || pcm[i] <= last+1));
            last = pcm[i];
        }
    }
    CHECK(gain == 1 && last == 7200);
}

typedef struct { SIZE_T commit, working; DWORD handles; } Usage;

static Usage usage(void) {
    PROCESS_MEMORY_COUNTERS_EX counters;
    Usage u;
    CHECK(GetProcessMemoryInfo(GetCurrentProcess(),(PROCESS_MEMORY_COUNTERS *)&counters,
                               sizeof(counters)));
    CHECK(GetProcessHandleCount(GetCurrentProcess(),&u.handles));
    u.commit = counters.PrivateUsage/1024;
    u.working = counters.WorkingSetSize/1024;
    return u;
}

static void report_usage(const char *phase, int minute, Usage u) {
    printf("%-10s %4d %12zu %12zu %9lu\n",phase,minute,u.commit,u.working,u.handles);
}

static Mix scene(int minute) {
    Mix m = default_mix();
    m.preset = minute % SOUND_COUNT;
    m.second = (minute+1+minute%5) % SOUND_COUNT;
    m.balance = (minute%5)*25;
    m.level = minute%4 ? 12+(minute*7)%189 : 4;
    m.sensitive = minute%2;
    m.motion = minute%4;
    m.tone = (minute*13)%101;
    m.tone2 = 100-m.tone;
    for (int i=0; i<SOUND_COUNT; ++i) m.trim[i] = 50+(i*9+minute)%51;
    return m;
}

static void endurance(void) {
    puts("Accelerated eight-hour simulated output, 48 kHz mono, 16 ms FIFO, seed 0x5eed42.");
    puts("One mix per minute, all seven voices, 15-minute final fade. No audio device.");
    puts("Test process       private KiB  working KiB   handles");
    cycle(NORMAL); /* Warm up thread creation and messaging before the baseline. */
    memset(&dev,0,sizeof(dev));
    dev.fault = ENDURANCE;
    Usage idle = usage(), first = {0}, low = {0}, high = {0};
    report_usage("before",0,idle);
    ULONGLONG start = GetTickCount64();
    Mix m = scene(0);
    CHECK(player_start(owner,&m));
    player_timer(origin_ms + BLOCKS*BLOCK_MS,900000);
    int peak = 0;
    for (int minute=1; minute<=MINUTES; ++minute) {
        await_event(full);
        CHECK(player_busy() && dev.writes == minute*PER_MINUTE);
        CHECK(dev.returned == dev.writes-QUEUE && dev.minute_peak > 0);
        peak = max(peak,dev.minute_peak);
        dev.minute_peak = 0;
        Usage u = usage();
        if (minute == 1) first = low = high = u;
        CHECK(u.handles == first.handles);
        low.commit = min(low.commit,u.commit);
        high.commit = max(high.commit,u.commit);
        low.working = min(low.working,u.working);
        high.working = max(high.working,u.working);
        if (minute == 1 || minute%60 == 0) report_usage("running",minute,u);
        if (minute == MINUTES) player_stop();
        else { m = scene(minute); player_change(&m); }
        CHECK(SetEvent(resume));
    }
    await_event(worker);
    MSG msg;
    CHECK(PeekMessageW(&msg,owner,WM_PLAYER_DONE,WM_PLAYER_DONE,PM_REMOVE));
    CHECK(player_finish() && !player_busy());
    CHECK(dev.opens == 1 && dev.closes == 1 && dev.notifications == 1);
    CHECK(dev.prepared == QUEUE+1 && dev.unprepared == dev.prepared);
    CHECK(dev.writes == BLOCKS && dev.returned == BLOCKS && dev.tails == 1);
    CHECK(test_clock()-origin_ms == 8*60*60*1000);
    Usage after = usage();
    report_usage("after",MINUTES,after);
    printf("480 active checks: private %zu..%zu KiB, working %zu..%zu KiB, handles %lu.\n",
           low.commit,high.commit,low.working,high.working,first.handles);
    /* Allow one Windows allocation granularity of process bookkeeping.
       Resident pages can be trimmed or paged in by the OS. */
    CHECK(high.commit <= first.commit+64 && after.commit <= idle.commit+64);
    CHECK(after.handles == idle.handles);
    printf("PASS %d FIFO blocks returned, %llu samples, peak %d/32768, silent stop tail, "
           "%llu ms elapsed.\n",dev.returned,(ULONGLONG)dev.returned*FRAMES,peak,
           GetTickCount64()-start);
}

static void normal_tests(void) {
    check_fade(10000);
    check_fade(900000);
    check_quiet_timer();
    puts("Passed 10 s and 15 min sample fades, quiet level, cancellation and tail.");
    Mix invalid = default_mix();
    invalid.second = SOUND_COUNT;
    CHECK(!player_start(owner,&invalid));
    invalid = a; invalid.level = 201;
    CHECK(!player_start(owner,&invalid));
    invalid = a; invalid.trim[FAN] = -1;
    CHECK(!player_start(owner,&invalid));
    for (int i=NORMAL; i<=FULL_MESSAGES; ++i) if (i!=CANNOT_CLOSE) cycle(i);
    for (int i=0; i<100; ++i) cycle(IMMEDIATE);
    DWORD before, after;
    CHECK(GetProcessHandleCount(GetCurrentProcess(),&before));
    for (int i=0; i<10000; ++i) cycle(BURST);
    CHECK(GetProcessHandleCount(GetCurrentProcess(),&after));
    CHECK(after <= before);
    printf("10,000 full start/stop cycles, handles %lu -> %lu.\n",before,after);
    cycle(CANNOT_CLOSE);
    CHECK(quarantined && !player_start(owner,&a));
    /* Only the mock can guarantee the stuck device holds no actual buffers. */
    CloseHandle(quarantined->ready);
    VirtualFree(quarantined,0,MEM_RELEASE);
    puts("Passed queue, fades, concurrent mixes, stalls, cleanup and restart.");
}

int main(int argc, char **argv) {
    if (argc > 2 || (argc == 2 && strcmp(argv[1],"--endurance"))) {
        fputs("Usage: device_test.exe [--endurance]\n",stderr);
        return 2;
    }
    owner = CreateWindowW(L"STATIC",L"",0,0,0,0,0,HWND_MESSAGE,NULL,NULL,NULL);
    full = CreateEventW(NULL,FALSE,FALSE,NULL);
    entered = CreateEventW(NULL,FALSE,FALSE,NULL);
    resume = CreateEventW(NULL,FALSE,FALSE,NULL);
    released = CreateEventW(NULL,FALSE,FALSE,NULL);
    CHECK(owner && full && entered && resume && released);
    if (argc == 2) endurance();
    else normal_tests();
    CloseHandle(full); CloseHandle(entered); CloseHandle(resume); CloseHandle(released);
    DestroyWindow(owner);
    return 0;
}
