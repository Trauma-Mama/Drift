#ifndef DRIFT_STARTUP_H
#define DRIFT_STARTUP_H

#include <windows.h>

/* Prevent a test linked against a release object from running by mistake. */
#ifdef QUIET_TEST
#define startup_init    test_startup_init
#define startup_enabled test_startup_enabled
#define startup_set     test_startup_set
#endif

BOOL startup_init(void);       /* First run opts in. A prior opt-out is success. */
BOOL startup_enabled(void);    /* Reports our Run entry, not Windows policy. */
BOOL startup_set(BOOL enabled);

#endif
