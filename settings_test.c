#ifndef QUIET_TEST
#error Compile settings_test.c and settings.c together with /DQUIET_TEST.
#endif
#include "settings.h"
#include <stdio.h>
#include <string.h>

extern WCHAR settings_test_dir[MAX_PATH];
BOOL settings_test_decode(Settings *s, char *bytes, DWORD size);

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "Failed line %d: %s\n", __LINE__, #expr); return 1; \
} } while (0)

static BOOL put(LPCWSTR path, const char *data, DWORD n)
{
    HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return FALSE;
    DWORD written;
    BOOL ok = WriteFile(h, data, n, &written, NULL) && n == written;
    CloseHandle(h);
    return ok;
}

static DWORD get(LPCWSTR path, char *data, DWORD capacity)
{
    HANDLE h = CreateFileW(path, GENERIC_READ, 0, NULL, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD n = 0;
    if (h != INVALID_HANDLE_VALUE) {
        if (!ReadFile(h, data, capacity - 1, &n, NULL)) n = 0;
        CloseHandle(h);
    }
    data[n] = 0;
    return n;
}

/* Compare fields, not structure padding. */
static BOOL equal(const Settings *a, const Settings *b)
{
    if (a->sensitive != b->sensitive || a->ceiling != b->ceiling ||
        a->fade != b->fade || a->motion != b->motion ||
        a->theme != b->theme || a->brightness != b->brightness || a->zoom != b->zoom ||
        a->tips != b->tips || a->minimal != b->minimal || a->favorite != b->favorite ||
        memcmp(a->trim, b->trim, sizeof(a->trim)) ||
        memcmp(a->keys, b->keys, sizeof(a->keys))) return FALSE;
    for (int i = 0; i < SLOTS; i++) {
        const Profile *x = &a->profiles[i], *y = &b->profiles[i];
        if (x->preset != y->preset || x->tone != y->tone || x->second != y->second ||
            x->tone2 != y->tone2 || x->balance != y->balance || x->motion != y->motion ||
            x->level != y->level || x->timer != y->timer || x->fade != y->fade ||
            wcscmp(x->name, y->name)) return FALSE;
    }
    return TRUE;
}

static unsigned random_word(void)
{
    static unsigned state = 37491;
    state = state * 1664525u + 1013904223u;
    return state;
}

int main(void)
{
    Settings defaults, current, loaded, bad;
    settings_defaults(&defaults);
    CHECK(defaults.sensitive && defaults.ceiling == 40 && defaults.favorite == -1);
    CHECK(defaults.motion == 2 && !defaults.fade && !defaults.minimal);
    for (int i = 0; i < SOUND_COUNT; i++) CHECK(defaults.trim[i] == 100);
    CHECK(settings_read(&loaded) && equal(&loaded, &defaults));
    WCHAR dir[MAX_PATH], file[MAX_PATH], temp[MAX_PATH], temp_root[MAX_PATH];
    CHECK(GetTempPathW(MAX_PATH, temp_root));
    CHECK(!wcsncmp(settings_test_dir, temp_root, wcslen(temp_root)));
    CHECK(wcscpy_s(dir, MAX_PATH, settings_test_dir) == 0 && dir[0]);
    CHECK(swprintf(file, MAX_PATH, L"%ls\\settings.ini", dir) > 0);
    CHECK(swprintf(temp, MAX_PATH, L"%ls\\settings.tmp", dir) > 0);

    /* A cleared name must not leak text or a saved mix from a deleted slot. */
    current = defaults;
    current.profiles[1].level = 142;
    wcscpy_s(current.profiles[1].name + 1, NAME_LEN - 1, L"private-tag");
    CHECK(settings_write(&current) && settings_read(&loaded) && equal(&loaded, &defaults));
    char data[2200], mutated[2200];
    CHECK(get(file, data, sizeof(data)));
    CHECK(!strstr(data, "private-tag") && !strstr(data, "142") && !strstr(data, ":\\"));
    CHECK(!strstr(data, "playing") && !strstr(data, "device") && !strstr(data, "history"));

    current = (Settings){
        .sensitive = 0, .ceiling = 200, .fade = 4, .motion = 3,
        .trim = {0, 1, 2, 50, 98, 99, 100}, .theme = 1, .brightness = 2,
        .zoom = 3, .tips = 2, .minimal = 1, .favorite = 4,
        .keys = {'Z', '9', VK_UP, VK_LEFT}
    };
    for (int i = 0; i < SLOTS; i++)
        current.profiles[i] = (Profile){ FILTERED, 100, OCEAN, i, 100, 3, 200, 3, 4,
                                        L"  海, = 🌊 café  " };
    for (int i = 0; i < NAME_LEN - 1; i++) current.profiles[0].name[i] = L'界';
    CHECK(settings_write(&current) && settings_read(&loaded) && equal(&loaded, &current));
    CHECK(GetFileAttributesW(temp) == INVALID_FILE_ATTRIBUTES);
    DWORD n = get(file, data, sizeof(data));
    CHECK(n && strstr(data, "  海, = 🌊 café  "));

#define REJECT(field, value) do { bad = current; bad.field = value; \
    CHECK(!settings_write(&bad)); } while (0)
    REJECT(sensitive, 2); REJECT(ceiling, 0); REJECT(ceiling, 201);
    REJECT(fade, 5); REJECT(motion, -1); REJECT(trim[2], 101);
    REJECT(theme, 3); REJECT(brightness, -1); REJECT(zoom, 4);
    REJECT(tips, 3); REJECT(minimal, 2); REJECT(favorite, 5);
    REJECT(keys[2], 'Z'); REJECT(keys[0], VK_ESCAPE); REJECT(keys[1], 'a');
    REJECT(profiles[4].name[0], 0); REJECT(profiles[1].name[0], '\n');
    REJECT(profiles[0].name[NAME_LEN-1], 'a'); REJECT(profiles[0].name[0], 0xD800);
    REJECT(profiles[0].level, 201); REJECT(profiles[1].timer, 4);
    REJECT(profiles[2].fade, 5); REJECT(profiles[0].balance, 101);
    REJECT(profiles[1].preset, SOUND_COUNT); REJECT(profiles[2].second, -1);
    REJECT(profiles[3].tone2, -1); REJECT(profiles[4].motion, 4);
    CHECK(settings_read(&loaded) && equal(&loaded, &current));

    /* Locking the destination fails reads and the final replace. */
    HANDLE lock = CreateFileW(file, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(lock != INVALID_HANDLE_VALUE);
    CHECK(!settings_read(&loaded) && equal(&loaded, &defaults));
    CHECK(!settings_write(&defaults));
    CloseHandle(lock);
    CHECK(GetFileAttributesW(temp) == INVALID_FILE_ATTRIBUTES);
    CHECK(settings_read(&loaded) && equal(&loaded, &current));
    CHECK(put(temp, "partial", 7));
    CHECK(settings_read(&loaded) && equal(&loaded, &current));
    CHECK(settings_write(&defaults) && settings_read(&loaded) && equal(&loaded, &defaults));
    CHECK(GetFileAttributesW(temp) == INVALID_FILE_ATTRIBUTES);

    CHECK(put(file, "", 0) && !settings_read(&loaded) && equal(&loaded, &defaults));
    CHECK(put(file, data, n - 1) && !settings_read(&loaded) && equal(&loaded, &defaults));
    memset(mutated, '7', sizeof(mutated));
    CHECK(put(file, mutated, sizeof(mutated)) && !settings_read(&loaded) && equal(&loaded, &defaults));
    const char *markers[] = {"sensitive=0", "ceiling=200", "keys=90", "海", "fade=4"};
    const char *replacements[] = {"sensitive=2", "ceiling=201", "keys=57", "\xff", "fade=9"};
    for (int i = 0; i < (int)ARRAYSIZE(markers); i++) {
        memcpy(mutated, data, n + 1);
        char *p = strstr(mutated, markers[i]);
        CHECK(p);
        memcpy(p, replacements[i], strlen(replacements[i]));
        CHECK(put(file, mutated, n) && !settings_read(&loaded) && equal(&loaded, &defaults));
    }

    /* Fuzz the same decoder as disk reads without writing 10,000 temp files. */
    int rejected = 0;
    for (int i = 0; i < 10000; i++) {
        DWORD size = n;
        memcpy(mutated, data, n);
        if (i % 4 == 0) size = random_word() % n;
        else if (i % 4 == 1) {
            size = random_word() % sizeof(mutated);
            for (DWORD j = 0; j < size; j++) mutated[j] = (char)(random_word() >> 24);
        } else {
            unsigned edits = 1 + random_word() % 4;
            while (edits--) {
                DWORD j = random_word() % n;
                mutated[j] ^= (char)(1u << (random_word() % 8));
            }
        }
        loaded = current;
        if (!settings_test_decode(&loaded, mutated, size)) {
            CHECK(equal(&loaded, &defaults));
            rejected++;
        } else {
            CHECK(loaded.ceiling >= 1 && loaded.ceiling <= 200);
            CHECK(loaded.favorite >= -1 && loaded.favorite < SLOTS);
            for (int j = 0; j < SLOTS; j++)
                CHECK(loaded.profiles[j].level >= 0 && loaded.profiles[j].level <= 200);
        }
    }
    CHECK(rejected >= 5000);
    settings_test_cleanup();
    CHECK(GetFileAttributesW(dir) == INVALID_FILE_ATTRIBUTES);
    printf("Settings passed: UTF-8, privacy, validation, I/O failures, interrupted save, "
           "10000 fuzz cases (%d rejected), test cleanup.\n", rejected);
    return 0;
}
