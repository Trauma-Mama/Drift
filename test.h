#pragma once
#ifndef QUIET_TEST
#error Requires simulated playback
#endif
#include <stdio.h>
#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr,"%s:%d failed: %s (Win32 %lu)\n",__FILE__,__LINE__,#test,GetLastError()); \
    return FALSE; \
} } while (0)
BOOL settled(void);
