/* Tells Windows where the DLLs of the engines are: in the folder given, or else beside the program.
   Without this, Windows takes its own older onnxruntime.dll from System32.
   Returns 1 for the folder given, 0 for the program's folder, and -1 when that folder holds no onnxruntime.dll. */
#include <stddef.h>
#include <stdint.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>

static int holds_runtime(const wchar_t *folder) {
    wchar_t file[MAX_PATH + 32];
    if (_snwprintf_s(file, MAX_PATH + 32, _TRUNCATE, L"%ls\\onnxruntime.dll", folder) < 0) return 0;
    return GetFileAttributesW(file) != INVALID_FILE_ATTRIBUTES;
}

static int32_t find(const uint8_t *given, size_t size) {
    wchar_t folder[MAX_PATH];
    if (!SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_DEFAULT_DIRS)) return -1;
    if (size == 0) {
        DWORD n = GetModuleFileNameW(NULL, folder, MAX_PATH);
        if (n == 0 || n >= MAX_PATH) return -1;
        wchar_t *slash = wcsrchr(folder, L'\\');
        if (slash == NULL) return -1;
        *slash = 0;
        return holds_runtime(folder) ? 0 : -1;
    }
    if (size >= MAX_PATH) return -1;
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)given, (int)size, folder, MAX_PATH - 1);
    if (n <= 0) return -1;
    folder[n] = 0;
    for (wchar_t *c = folder; *c; c++) if (*c == L'/') *c = L'\\';
    if (!holds_runtime(folder)) return -1;
    return AddDllDirectory(folder) ? 1 : -1;
}
static int32_t last_found = 0;

int32_t parley_dlls_find(const uint8_t *given, size_t size) {
    last_found = find(given, size);
    return last_found;
}

/* What the last search found, for a caller that cannot read the environment. */
int32_t parley_dlls_found(void) { return last_found; }
#else
int32_t parley_dlls_find(const uint8_t *given, size_t size) { (void)given; (void)size; return 0; }
int32_t parley_dlls_found(void) { return 0; }
#endif
