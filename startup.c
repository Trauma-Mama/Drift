#include "startup.h"
#include <string.h>
#include <wchar.h>

#ifdef QUIET_TEST
#include <stdlib.h>

/* Isolate both registry locations even when testing the entire tray app. */
WCHAR test_run_key[80], test_pref_key[80];
#define RUN_KEY  test_run_key
#define PREF_KEY test_pref_key

static void remove_test_keys(void)
{
    if (test_run_key[0]) RegDeleteKeyW(HKEY_CURRENT_USER, test_run_key);
    if (test_pref_key[0]) RegDeleteKeyW(HKEY_CURRENT_USER, test_pref_key);
}

static BOOL new_test_key(WCHAR *key, WCHAR suffix)
{
    HKEY handle;
    DWORD disposition;
    swprintf(key, 80, L"Software\\DriftSoundTest-%lu-%lc", GetCurrentProcessId(), suffix);
    LSTATUS err = RegCreateKeyExW(HKEY_CURRENT_USER, key, 0, NULL, REG_OPTION_VOLATILE,
                                 KEY_READ | KEY_WRITE, NULL, &handle, &disposition);
    if (err == ERROR_SUCCESS) RegCloseKey(handle);
    if (err == ERROR_SUCCESS && disposition == REG_CREATED_NEW_KEY) return TRUE;
    key[0] = 0;  /* Never remove a key we didn't create. */
    return FALSE;
}

static BOOL prepare_test_keys(void)
{
    static BOOL attempted;
    if (!attempted) {
        attempted = TRUE;
        if (atexit(remove_test_keys) || !new_test_key(test_run_key, L'R') ||
            !new_test_key(test_pref_key, L'P')) return FALSE;
    }
    return test_run_key[0] && test_pref_key[0];
}
#else
#define RUN_KEY  L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"
#define PREF_KEY L"Software\\DriftSound"
#endif

#define RUN_NAME  L"DriftSound"
#define PREF_NAME L"RegisteredCommand"

/* Run commands are limited to 260 characters. Reject paths that won't fit. */
enum { CAP = 261 };
typedef struct {
    WCHAR current[CAP], registered[CAP], run[CAP];
    BOOL known, enabled;
} Startup;

static BOOL read_string(LPCWSTR key, LPCWSTR name, WCHAR *text, BOOL *exists)
{
    DWORD cb = CAP * sizeof(WCHAR);
    LSTATUS err = RegGetValueW(HKEY_CURRENT_USER, key, name, RRF_RT_REG_SZ,
                              NULL, text, &cb);
    *exists = err == ERROR_SUCCESS;
    if (err == ERROR_FILE_NOT_FOUND) {
        text[0] = 0;
        return TRUE;
    }
    return *exists && cb == (wcslen(text) + 1) * sizeof(WCHAR);
}

static BOOL inspect(Startup *s)
{
#ifdef QUIET_TEST
    if (!prepare_test_keys()) return FALSE;
#endif
    static const WCHAR suffix[] = L"\" --startup";
    const DWORD room = CAP - ARRAYSIZE(suffix);
    s->current[0] = L'"';
    DWORD length = GetModuleFileNameW(NULL, s->current + 1, room);
    if (!length || length >= room) return FALSE;
    memcpy(s->current + length + 1, suffix, sizeof(suffix));
    if (!read_string(PREF_KEY, PREF_NAME, s->registered, &s->known) ||
        !read_string(RUN_KEY, RUN_NAME, s->run, &s->enabled)) return FALSE;
    /* Leave a conflicting value alone, even if it has our name. */
    return !s->enabled || !wcscmp(s->run, s->current) ||
           (s->known && s->registered[0] && !wcscmp(s->run, s->registered));
}

static BOOL save(const Startup *s, BOOL enable)
{
    DWORD cb = (DWORD)((wcslen(s->current) + 1) * sizeof(WCHAR));
    if (enable && wcscmp(s->run, s->current) &&
        RegSetKeyValueW(HKEY_CURRENT_USER, RUN_KEY, RUN_NAME, REG_SZ,
                        s->current, cb) != ERROR_SUCCESS) return FALSE;
    /* Keep the marker on opt-out. A missing Run entry then means "off",
       including when the user deletes that entry outside the app. */
    if ((!s->known || (enable && wcscmp(s->registered, s->current))) &&
        RegSetKeyValueW(HKEY_CURRENT_USER, PREF_KEY, PREF_NAME, REG_SZ,
                        s->current, cb) != ERROR_SUCCESS) return FALSE;
    return enable || !s->enabled ||
           RegDeleteKeyValueW(HKEY_CURRENT_USER, RUN_KEY, RUN_NAME) == ERROR_SUCCESS;
}

BOOL startup_init(void)
{
    Startup s;
    if (!inspect(&s)) return FALSE;
    if (s.known && !s.enabled) return TRUE;
    return save(&s, TRUE);  /* Also updates a moved executable's owned entry. */
}

BOOL startup_enabled(void)
{
    Startup s;
    return inspect(&s) && s.enabled;
}

BOOL startup_set(BOOL enabled)
{
    Startup s;
    return inspect(&s) && save(&s, enabled);
}
