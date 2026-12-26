#include "settings.h"
#include <stdio.h>
#include <string.h>

void settings_defaults(Settings *s)
{
    *s = (Settings){ .sensitive = 1, .ceiling = 40, .motion = 2, .favorite = -1 };
    for (int i = 0; i < SOUND_COUNT; i++) s->trim[i] = 100;
}

/* Fixed-order UTF-8 INI. One schema and one set of limits for both directions.
   Never serialize the C structs, unused profile data or any live player state. */
enum { MAX_INI = 2048 };
typedef struct {
    char *at, *end;
    BOOL writing;
} Ini;

static BOOL token(Ini *f, const char *text)
{
    size_t n = strlen(text);
    if (n > (size_t)(f->end - f->at)) return FALSE;
    if (f->writing) memcpy(f->at, text, n);
    else if (memcmp(f->at, text, n)) return FALSE;
    f->at += n;
    return TRUE;
}

static BOOL newline(Ini *f)
{
    if (f->writing) return token(f, "\r\n");
    return token(f, "\r\n") || token(f, "\n");
}

static BOOL number(Ini *f, const char *key, int *value, int low, int high)
{
    if (!token(f, key)) return FALSE;
    if (f->writing) {
        if (*value < low || *value > high) return FALSE;
        char digits[12];
        return snprintf(digits, sizeof(digits), "%d", *value) > 0 && token(f, digits);
    }
    if (low < 0 && token(f, "-1")) {
        *value = -1;  /* No favorite. */
        return TRUE;
    }
    int n = 0, digits = 0;
    while (f->at < f->end && *f->at >= '0' && *f->at <= '9') {
        if (++digits > 3) return FALSE;
        n = n * 10 + (*f->at++ - '0');
    }
    if (!digits || n < low || n > high) return FALSE;
    *value = n;
    return TRUE;
}

/* The name is the last field, so spaces, punctuation and commas are literal. */
static BOOL profile_name(Ini *f, WCHAR *name)
{
    if (!token(f, ",")) return FALSE;
    if (!f->writing) {
        char *start = f->at;
        while (f->at < f->end && *f->at != '\r' && *f->at != '\n') f->at++;
        int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, start,
                                   (int)(f->at - start), name, NAME_LEN - 1);
        if (!n) return FALSE;
        name[n] = 0;
    }
    int n = 0;
    while (n < NAME_LEN && name[n]) {
        if (name[n++] < L' ') return FALSE;
    }
    if (!n || n == NAME_LEN) return FALSE;
    if (f->writing) {
        int room = (int)(f->end - f->at);
        if (!room) return FALSE;
        int bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, name,
                                        n, f->at, room, NULL, NULL);
        if (!bytes) return FALSE;
        f->at += bytes;
    }
    return newline(f);
}

static BOOL profile(Ini *f, Profile *p)
{
    if (f->writing && !p->name[0]) return newline(f);
    if (!f->writing && newline(f)) return TRUE;
    return number(f, "", &p->preset, 0, SOUND_COUNT - 1) &&
           number(f, ",", &p->tone, 0, 100) &&
           number(f, ",", &p->second, 0, SOUND_COUNT - 1) &&
           number(f, ",", &p->tone2, 0, 100) &&
           number(f, ",", &p->balance, 0, 100) &&
           number(f, ",", &p->motion, 0, 3) &&
           number(f, ",", &p->level, 0, 200) &&
           number(f, ",", &p->timer, 0, 3) &&
           number(f, ",", &p->fade, 0, 4) && profile_name(f, p->name);
}

static BOOL settings_ini(Ini *f, Settings *s)
{
    if (!token(f, "[Drift 1]") || !newline(f) ||
        !number(f, "sensitive=", &s->sensitive, 0, 1) || !newline(f) ||
        !number(f, "ceiling=", &s->ceiling, 1, 200) || !newline(f) ||
        !number(f, "fade=", &s->fade, 0, 4) || !newline(f) ||
        !number(f, "motion=", &s->motion, 0, 3) || !newline(f)) return FALSE;
    for (int i = 0; i < SOUND_COUNT; i++)
        if (!number(f, i ? "," : "trim=", &s->trim[i], 0, 100)) return FALSE;
    if (!newline(f) ||
        !number(f, "theme=", &s->theme, 0, 2) || !newline(f) ||
        !number(f, "brightness=", &s->brightness, 0, 2) || !newline(f) ||
        !number(f, "zoom=", &s->zoom, 0, 3) || !newline(f) ||
        !number(f, "tips=", &s->tips, 0, 2) || !newline(f) ||
        !number(f, "minimal=", &s->minimal, 0, 1) || !newline(f) ||
        !number(f, "favorite=", &s->favorite, -1, SLOTS - 1) || !newline(f)) return FALSE;
    for (int i = 0; i < SHORTCUTS; i++) {
        if (!number(f, i ? "," : "keys=", &s->keys[i], 0, 'Z')) return FALSE;
        int k = s->keys[i];
        if (!k) continue;
        if (!(k >= 'A' && k <= 'Z') && !(k >= '0' && k <= '9') &&
            !(k >= VK_LEFT && k <= VK_DOWN)) return FALSE;
        for (int j = 0; j < i; j++) if (k == s->keys[j]) return FALSE;
    }
    if (!newline(f)) return FALSE;
    for (int i = 0; i < SLOTS; i++) {
        char key[] = "profile1=";
        key[7] = (char)('1' + i);
        if (!token(f, key) || !profile(f, &s->profiles[i])) return FALSE;
    }
    return s->favorite == -1 || s->profiles[s->favorite].name[0];
}

/* Only commit a complete, valid file. No successful prefix can change a limit. */
static BOOL decode(Settings *s, char *bytes, DWORD size)
{
    Settings parsed = {0};
    Ini f = { bytes, bytes + size, FALSE };
    if (size > MAX_INI || memchr(bytes, 0, size) ||
        !settings_ini(&f, &parsed) || f.at != f.end) {
        settings_defaults(s);
        return FALSE;
    }
    *s = parsed;
    return TRUE;
}

#ifdef QUIET_TEST
#include <stdlib.h>
WCHAR settings_test_dir[MAX_PATH];

BOOL settings_test_decode(Settings *s, char *bytes, DWORD size)
{
    return decode(s, bytes, size);
}

void settings_test_cleanup(void)
{
    if (!settings_test_dir[0]) return;
    WCHAR path[MAX_PATH];
    if (swprintf(path, MAX_PATH, L"%ls\\settings.ini", settings_test_dir) > 0)
        DeleteFileW(path);
    if (swprintf(path, MAX_PATH, L"%ls\\settings.tmp", settings_test_dir) > 0)
        DeleteFileW(path);
    RemoveDirectoryW(settings_test_dir);
    settings_test_dir[0] = 0;
}

static BOOL test_directory(void)
{
    if (settings_test_dir[0]) return TRUE;
    WCHAR temp[MAX_PATH], path[MAX_PATH];
    DWORD n = GetTempPathW(MAX_PATH, temp);
    if (!n || n >= MAX_PATH || swprintf(path, MAX_PATH, L"%lsDriftSound-test-%lu-%llu",
        temp, GetCurrentProcessId(), GetTickCount64()) < 0) return FALSE;
    if (atexit(settings_test_cleanup) || !CreateDirectoryW(path, NULL)) return FALSE;
    wcscpy_s(settings_test_dir, MAX_PATH, path);
    return TRUE;
}
#endif

static BOOL paths(WCHAR *file, WCHAR *tmp)
{
#ifdef QUIET_TEST
    if (!test_directory()) return FALSE;
    LPCWSTR dir = settings_test_dir;
#else
    WCHAR base[MAX_PATH], dir[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    if (!n || n >= MAX_PATH || swprintf(dir, MAX_PATH, L"%ls\\DriftSound", base) < 0)
        return FALSE;
    if (tmp && !CreateDirectoryW(dir, NULL) && GetLastError() != ERROR_ALREADY_EXISTS)
        return FALSE;
#endif
    return swprintf(file, MAX_PATH, L"%ls\\settings.ini", dir) > 0 &&
           (!tmp || swprintf(tmp, MAX_PATH, L"%ls\\settings.tmp", dir) > 0);
}

BOOL settings_read(Settings *s)
{
    settings_defaults(s);
    WCHAR file[MAX_PATH];
    if (!paths(file, NULL)) return FALSE;
    HANDLE h = CreateFileW(file, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                            NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
    }
    char bytes[MAX_INI + 1];
    DWORD n;
    BOOL ok = ReadFile(h, bytes, sizeof(bytes), &n, NULL);
    CloseHandle(h);
    return ok && decode(s, bytes, n);
}

BOOL settings_write(const Settings *s)
{
    char bytes[MAX_INI];
    Ini f = { bytes, bytes + sizeof(bytes), TRUE };
    Settings copy = *s;
    WCHAR file[MAX_PATH], tmp[MAX_PATH];
    if (!settings_ini(&f, &copy) || !paths(file, tmp)) return FALSE;

    /* A crash can leave a partial temporary file. Ignore it on reads and
       remove it before the next save. Never open a stale file for writing. */
    if (!DeleteFileW(tmp) && GetLastError() != ERROR_FILE_NOT_FOUND) return FALSE;
    HANDLE h = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return FALSE;
    DWORD size = (DWORD)(f.at - bytes), written;
    BOOL ok = WriteFile(h, bytes, size, &written, NULL) && written == size && FlushFileBuffers(h);
    if (!CloseHandle(h)) ok = FALSE;
    if (ok && MoveFileExW(tmp, file, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return TRUE;
    DeleteFileW(tmp);
    return FALSE;
}
