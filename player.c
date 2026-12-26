#include "player.h"
#include "mixer.h"
#include <process.h>
#include <string.h>
#ifndef QUIET_TEST
#include <mmsystem.h>
#endif

enum { RATE = 48000, BLOCK_MS = 16, FRAMES = RATE * BLOCK_MS / 1000,
       QUEUE = 3, TAIL = QUEUE };

/* All packet storage belongs to the worker. Three packets can play ahead.
   One extra packet lets Stop queue a fade even when all three are busy. */
typedef struct {
    short samples[QUEUE + 1][FRAMES];
#ifdef QUIET_TEST
    ULONGLONG due[QUEUE + 1], end;
#else
    HANDLE ready;
    HWAVEOUT device;
    WAVEHDR header[QUEUE + 1];
    int prepared;
#endif
} Output;

static HANDLE worker, stop_event;
static SRWLOCK control_lock = SRWLOCK_INIT;
static Mix controls;
typedef struct { ULONGLONG deadline, fade_ms; } SleepTimer;
static SleepTimer sleep_timer;
enum { PENDING, FINISHED, FAILED_OUTPUT };
static volatile LONG result;
static Output *quarantined;

static BOOL stopping(void) {
    return WaitForSingleObject(stop_event, 0) == WAIT_OBJECT_0;
}

#ifdef QUIET_TEST
/* Replace the device with a clock. No audio output API in this build. */
static BOOL output_open(Output *out) {
    out->end = GetTickCount64();
    return TRUE;
}

static BOOL output_write(Output *out, int slot) {
    /* Consume each sample so an optimized test still exercises the DSP. */
    const volatile short *pcm = out->samples[slot];
    for (int i = 0; i < FRAMES; ++i) (void)pcm[i];
    ULONGLONG now = GetTickCount64();
    if (out->end < now) out->end = now;
    out->end += BLOCK_MS;
    out->due[slot] = out->end;
    return TRUE;
}

static BOOL output_wait(Output *out, int slot) {
    ULONGLONG now = GetTickCount64();
    DWORD delay = out->due[slot] > now ? (DWORD)(out->due[slot] - now) : 0;
    if (slot == TAIL) {
        Sleep(delay);
        return TRUE;
    }
    return WaitForSingleObject(stop_event, delay) == WAIT_TIMEOUT;
}

static BOOL output_close(Output *out) { (void)out; return TRUE; }

#else
static BOOL output_open(Output *out) {
    WAVEFORMATEX format = { WAVE_FORMAT_PCM, 1, RATE, RATE * 2, 2, 16, 0 };
    HWAVEOUT device = NULL;
    out->ready = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (!out->ready) return FALSE;
    if (waveOutOpen(&device, WAVE_MAPPER, &format,
                    (DWORD_PTR)out->ready, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR)
        return FALSE;
    out->device = device;
    for (int i = 0; i <= TAIL && !stopping(); ++i) {
        WAVEHDR *h = &out->header[i];
        h->lpData = (LPSTR)out->samples[i];
        h->dwBufferLength = sizeof(out->samples[i]);
        if (waveOutPrepareHeader(out->device, h, sizeof(*h)) != MMSYSERR_NOERROR)
            return FALSE;
        ++out->prepared;
    }
    return TRUE;
}

static BOOL output_write(Output *out, int slot) {
    return waveOutWrite(out->device, &out->header[slot], sizeof(WAVEHDR))
           == MMSYSERR_NOERROR;
}

static BOOL output_wait(Output *out, int slot) {
    HANDLE wake[2] = { stop_event, out->ready };
    volatile WAVEHDR *h = &out->header[slot];
    /* Multiple returns can share an event. Check the packet each time.
       A stalled device must not trap the Stop button while draining. */
    ULONGLONG start = GetTickCount64();
    DWORD limit = slot == TAIL ? 100 : 750;
    while (h->dwFlags & WHDR_INQUEUE) {
        ULONGLONG elapsed = GetTickCount64() - start;
        if (elapsed >= limit) return FALSE;
        DWORD ms = limit - (DWORD)elapsed;
        if (slot == TAIL) {
            if (WaitForSingleObject(out->ready, ms) != WAIT_OBJECT_0)
                return FALSE;
        } else if (WaitForMultipleObjects(2, wake, FALSE, ms) != WAIT_OBJECT_0 + 1) {
            return FALSE;
        }
    }
    return TRUE;
}

static BOOL output_close(Output *out) {
    BOOL ok = TRUE;
    if (out->device) {
        if (waveOutReset(out->device) != MMSYSERR_NOERROR) {
            ok = FALSE;
            waveOutReset(out->device);
        }
        for (int i = 0; i < out->prepared; ++i) {
            WAVEHDR *h = &out->header[i];
            if (waveOutUnprepareHeader(out->device,h,sizeof(*h)) != MMSYSERR_NOERROR) {
                ok = FALSE;
                waveOutReset(out->device);
                waveOutUnprepareHeader(out->device,h,sizeof(*h));
            }
        }
        if (waveOutClose(out->device) != MMSYSERR_NOERROR) {
            ok = FALSE;
            if (waveOutClose(out->device) != MMSYSERR_NOERROR) {
                /* Never give a possibly live driver dead buffers or a reused
                   callback handle. Keep this one allocation until exit and
                   forbid another stream if the device cannot be closed. */
                quarantined = out;
                return FALSE;
            }
        }
    }
    if (out->ready) CloseHandle(out->ready);
    return ok;
}
#endif

/* A complete settings snapshot changes at a block boundary. No device
   call, rendering, allocation or wait happens while the lock is held. */
static BOOL valid_mix(const Mix *m) {
    if (!m || (unsigned)m->preset >= SOUND_COUNT || (unsigned)m->second >= SOUND_COUNT ||
        (unsigned)m->tone > 100 || (unsigned)m->tone2 > 100 ||
        (unsigned)m->balance > 100 || (unsigned)m->level > 200 ||
        (unsigned)m->sensitive > 1 || (unsigned)m->motion > 3) return FALSE;
    for (int i = 0; i < SOUND_COUNT; ++i)
        if ((unsigned)m->trim[i] > 100) return FALSE;
    return TRUE;
}

static void publish(const Mix *m) {
    AcquireSRWLockExclusive(&control_lock);
    controls = *m;
    ReleaseSRWLockExclusive(&control_lock);
}

static Mix settings(SleepTimer *timer) {
    AcquireSRWLockShared(&control_lock);
    Mix m = controls;
    *timer = sleep_timer;
    ReleaseSRWLockShared(&control_lock);
    return m;
}

void player_change(const Mix *m) {
    if (worker && !stopping() && valid_mix(m)) publish(m);
}

void player_timer(ULONGLONG deadline, ULONGLONG fade_ms) {
    if (!worker || stopping()) return;
    AcquireSRWLockExclusive(&control_lock);
    sleep_timer.deadline = deadline;
    sleep_timer.fade_ms = fade_ms;
    ReleaseSRWLockExclusive(&control_lock);
}

/* Keep the timer independent of the half-percent volume scale. The next
   packet follows the blocks already submitted. Interpolate from the last
   endpoint so coarse clock ticks never make steps at packet boundaries. */
static double sleep_envelope(short *pcm, SleepTimer timer, ULONGLONG now,
                             int ahead, double gain, BOOL tail) {
    int first = 0, end = FRAMES;
    double target = 1;
    if (timer.deadline) {
        ULONGLONG start = now + (unsigned)ahead * BLOCK_MS;
        ULONGLONG left = timer.deadline > start ? timer.deadline - start : 0;
        if (left <= BLOCK_MS) {
            end = (int)left * (RATE / 1000);
            target = 0;
        } else if (left - BLOCK_MS < timer.fade_ms) {
            target = (double)(left - BLOCK_MS) / (double)timer.fade_ms;
        }
        if (gain == 1 && target == 1) return 1; /* No sample work before fade. */
        if (gain == 1 && left > timer.fade_ms)
            first = (int)(left - timer.fade_ms) * (RATE / 1000);
    }
    /* Cancel or extend a running timer without a sudden rise. Never
       restore volume while draining a Stop, even if the timer was reset. */
    if (target > gain) target = tail ? gain : min(target, gain + BLOCK_MS / 450.0);
    if (end > first) {
        double step = (target - gain) / (end - first);
        for (int i=first; i<end; ++i) {
            double value = pcm[i] * (gain + (i-first)*step);
            pcm[i] = (short)(value + (value < 0 ? -0.5 : 0.5));
        }
    }
    if (end < FRAMES) memset(pcm + end,0,(FRAMES - end)*sizeof(short));
    return target;
}

static BOOL stream(Output *out) {
    SleepTimer timer;
    Mix m = settings(&timer);
    Mixer mixer;
    mixer_init(&mixer, RATE, (unsigned)GetTickCount64() ^ GetCurrentThreadId(), &m);
    if (stopping()) return TRUE;
    if (!output_open(out)) return FALSE;
    int queued = 0;
    double gain = 1;
    int slot = 0;
    while (!stopping()) {
        if (!output_wait(out,slot)) {
            if (!stopping()) return FALSE;    /* Device stopped returning packets. */
            break;
        }
        if (stopping()) break;
        m = settings(&timer);
        mixer_render(&mixer,out->samples[slot],FRAMES,&m);
        if (timer.deadline || gain != 1)
            gain = sleep_envelope(out->samples[slot],timer,GetTickCount64(),
                                  min(queued,QUEUE-1),gain,FALSE);
        if (!queued && stopping()) return TRUE;
        if (!output_write(out,slot)) return FALSE;
        if (queued < QUEUE) ++queued;
        slot = (slot + 1) % QUEUE;
    }
    if (!queued) return TRUE;
    /* Continue the last submitted mix through the stop ramp. */
    short *tail = out->samples[TAIL];
    mixer_render(&mixer,tail,FRAMES,&m);
    if (timer.deadline || gain != 1)
        sleep_envelope(tail,timer,GetTickCount64(),queued,gain,TRUE);
    for (int i = 0; i < FRAMES; ++i)
        tail[i] = (short)(tail[i] * (FRAMES - 1 - i) / FRAMES);
    return output_write(out,TAIL) && output_wait(out,TAIL);
}

static unsigned __stdcall play(void *owner) {
    BOOL ok = TRUE;
    if (!stopping()) {
        Output *out = VirtualAlloc(NULL,sizeof(*out),MEM_COMMIT | MEM_RESERVE,PAGE_READWRITE);
        if (!out) ok = FALSE;
        else {
            ok = stream(out);
            if (!output_close(out)) ok = FALSE;
            if (out != quarantined) VirtualFree(out,0,MEM_RELEASE);
        }
    }
    /* Publish only after device cleanup. After posting, never access
       playback state again. The UI need not wait for thread teardown. */
    InterlockedExchange(&result,ok ? FINISHED : FAILED_OUTPUT);
    while (!PostMessageW((HWND)owner,WM_PLAYER_DONE,0,0)) {
        if (GetLastError() != ERROR_NOT_ENOUGH_QUOTA || !IsWindow((HWND)owner)) break;
        Sleep(10);
    }
    return 0;
}

BOOL player_start(HWND hwnd, const Mix *m) {
    if (worker || quarantined || !hwnd || !valid_mix(m)) return FALSE;
    sleep_timer.deadline = sleep_timer.fade_ms = 0; /* No worker while idle. */
    publish(m);
    stop_event = CreateEventW(NULL,TRUE,FALSE,NULL);
    if (!stop_event) return FALSE;
    InterlockedExchange(&result,PENDING);
    worker = (HANDLE)_beginthreadex(NULL,0,play,hwnd,0,NULL);
    if (worker) return TRUE;
    CloseHandle(stop_event);
    stop_event = NULL;
    return FALSE;
}

void player_stop(void) {
    if (worker) SetEvent(stop_event);
}

BOOL player_busy(void) {
    return worker != NULL;
}

BOOL player_finish(void) {
    if (!worker) return TRUE;
    LONG status = InterlockedCompareExchange(&result,PENDING,PENDING);
    if (status == PENDING) return TRUE;  /* Ignore a premature message. */
    CloseHandle(worker);
    CloseHandle(stop_event);
    worker = stop_event = NULL;
    return status == FINISHED;
}
