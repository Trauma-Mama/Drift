#ifndef QUIET_TEST
#error Compile BOTH startup.c and startup_test.c with /DQUIET_TEST.
#endif
#include "startup.h"
#include <stdio.h>
#include <wchar.h>

extern WCHAR test_run_key[80], test_pref_key[80];
#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "Failed line %d: %s\n", __LINE__, #expr); return 1; \
} } while (0)

static BOOL run_equals(LPCWSTR expected)
{
    WCHAR value[261];
    DWORD size = sizeof(value);
    return RegGetValueW(HKEY_CURRENT_USER, test_run_key, L"DriftSound",
                        RRF_RT_REG_SZ, NULL, value, &size) == ERROR_SUCCESS &&
           !wcscmp(expected, value);
}

int main(void)
{
    WCHAR path[261], expected[261];
    const WCHAR other[] = L"\"C:\\Other App\\Example.exe\" --startup";
    DWORD len = GetModuleFileNameW(NULL, path, 261);
    CHECK(len > 0 && len < 261);
    CHECK(swprintf(expected, 261, L"\"%ls\" --startup", path) > 0);
    CHECK(startup_init() && startup_enabled() && run_equals(expected));
    CHECK(startup_init() && run_equals(expected));
    CHECK(startup_set(FALSE) && !startup_enabled());
    CHECK(startup_init() && !startup_enabled());
    CHECK(startup_set(TRUE) && startup_enabled() && run_equals(expected));
    CHECK(RegDeleteKeyValueW(HKEY_CURRENT_USER, test_run_key, L"DriftSound") == ERROR_SUCCESS);
    CHECK(startup_init() && !startup_enabled());
    CHECK(RegSetKeyValueW(HKEY_CURRENT_USER, test_run_key, L"DriftSound",
                          REG_SZ, other, sizeof(other)) == ERROR_SUCCESS);
    CHECK(!startup_init() && !startup_set(FALSE) && !startup_set(TRUE) && run_equals(other));
    CHECK(RegSetKeyValueW(HKEY_CURRENT_USER, test_pref_key, L"RegisteredCommand",
                          REG_SZ, other, sizeof(other)) == ERROR_SUCCESS);
    CHECK(startup_init() && startup_enabled() && run_equals(expected));
    CHECK(startup_set(FALSE) && !startup_enabled());
    puts("Isolated startup tests passed: quoting, opt-out, re-enable, external deletion, conflict, move.");
    return 0;
}
