#pragma once
#include <windows.h>
#include "mix.h"

/* Call from the UI thread. Every successful start gets one completion,
   including early cancellation and device errors. Stop only signals the
   worker. Keep the owner alive until WM_PLAYER_DONE and call player_finish
   there before starting again. FALSE from finish means an output error. */
#define WM_PLAYER_DONE (WM_APP + 17)

BOOL player_start(HWND hwnd, const Mix *m);
void player_change(const Mix *m);
/* Absolute GetTickCount64 deadline. Zero disables the sleep envelope. */
void player_timer(ULONGLONG deadline, ULONGLONG fade_ms);
void player_stop(void);
BOOL player_busy(void);
BOOL player_finish(void);
