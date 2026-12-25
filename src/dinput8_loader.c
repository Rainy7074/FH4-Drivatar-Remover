#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <unknwn.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

/*
 * FH4Mods loader v2.0.0
 *
 * This file is compiled as dinput8.dll and placed in the ForzaHorizon4 game
 * directory.  The game imports DirectInput8Create from dinput8.dll.  Windows
 * resolves that import from the executable directory before System32, so this
 * copy is loaded at game startup without a launcher, service, scheduled task,
 * registry change, or Steam configuration change.
 *
 * The real system dinput8.dll is loaded by full path and DirectInput8Create is
 * forwarded unchanged.  After the loader has returned from DllMain, a worker
 * thread loads FH4Mods\*.asi and FH4Mods\*\*.asi.
 */

#define LOADER_VERSION L"2.0.0"
#define MAX_WIDE_PATH 32768
#define MAX_MOD_DEPTH 2

typedef HRESULT (WINAPI *PFN_DirectInput8Create)(
    HINSTANCE, DWORD, const IID *, LPVOID *, LPUNKNOWN);

static INIT_ONCE g_real_once = INIT_ONCE_STATIC_INIT;
static HMODULE g_real_dinput;
static FARPROC g_real_create;
static DWORD g_real_init_error;

static BOOL CALLBACK InitRealDirectInput(PINIT_ONCE once, PVOID param, PVOID *context)
{
    wchar_t system_dir[MAX_PATH];
    wchar_t system_dll[MAX_PATH];
    UINT n;
    (void)once; (void)param; (void)context;

    n = GetSystemDirectoryW(system_dir, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) {
        g_real_init_error = GetLastError();
        return TRUE;
    }
    if (swprintf(system_dll, MAX_PATH, L"%ls\\dinput8.dll", system_dir) < 0) {
        g_real_init_error = ERROR_INSUFFICIENT_BUFFER;
        return TRUE;
    }

    g_real_dinput = LoadLibraryW(system_dll);
    if (g_real_dinput == NULL) {
        g_real_init_error = GetLastError();
        return TRUE;
    }
    g_real_create = GetProcAddress(g_real_dinput, "DirectInput8Create");
    if (g_real_create == NULL) g_real_init_error = GetLastError();
    return TRUE;
}

/* The one export imported by ForzaHorizon4.exe.  Forward it to the system DLL. */
__declspec(dllexport) HRESULT WINAPI DirectInput8Create(
    HINSTANCE hinst, DWORD dwVersion, const IID *riidltf,
    LPVOID *ppvOut, LPUNKNOWN punkOuter)
{
    InitOnceExecuteOnce(&g_real_once, InitRealDirectInput, NULL, NULL);
    if (g_real_create == NULL) {
        DWORD e = g_real_init_error ? g_real_init_error : ERROR_PROC_NOT_FOUND;
        return HRESULT_FROM_WIN32(e);
    }
    return ((PFN_DirectInput8Create)g_real_create)(
        hinst, dwVersion, riidltf, ppvOut, punkOuter);
}

static void WriteUtf8(HANDLE log, const wchar_t *text)
{
    if (log == NULL || log == INVALID_HANDLE_VALUE || text == NULL) return;
    int needed = WideCharToMultiByte(CP_UTF8, 0, text, -1, NULL, 0, NULL, NULL);
    if (needed <= 1) return;
    char stack_buf[2048];
    char *buf = stack_buf;
    if ((size_t)needed > sizeof(stack_buf)) {
        buf = (char *)HeapAlloc(GetProcessHeap(), 0, (SIZE_T)needed);
        if (buf == NULL) return;
    }
    if (WideCharToMultiByte(CP_UTF8, 0, text, -1, buf, needed, NULL, NULL) > 0) {
        DWORD written = 0;
        WriteFile(log, buf, (DWORD)(needed - 1), &written, NULL);
    }
    if (buf != stack_buf) HeapFree(GetProcessHeap(), 0, buf);
}

static void LogLine(HANDLE log, const wchar_t *fmt, ...)
{
    wchar_t body[1536];
    wchar_t line[1800];
    SYSTEMTIME st;
    va_list ap;

    if (log == NULL || log == INVALID_HANDLE_VALUE) return;
    body[0] = 0;
    va_start(ap, fmt);
    vswprintf(body, 1536, fmt, ap);
    va_end(ap);
    body[1535] = 0;
    GetLocalTime(&st);
    swprintf(line, 1800, L"[%04u-%02u-%02u %02u:%02u:%02u] %ls\r\n",
             st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, body);
    line[1799] = 0;
    WriteUtf8(log, line);
    FlushFileBuffers(log);
}

static BOOL IsForzaExecutable(const wchar_t *exe_path)
{
    const wchar_t *name = wcsrchr(exe_path, L'\\');
    if (name == NULL) name = exe_path; else name++;
    return _wcsicmp(name, L"ForzaHorizon4.exe") == 0;
}

static void LoadOneAsi(const wchar_t *directory, const wchar_t *file_name, HANDLE log)
{
    wchar_t path[MAX_WIDE_PATH];
    HMODULE module;
    DWORD error;

    if (swprintf(path, MAX_WIDE_PATH, L"%ls\\%ls", directory, file_name) < 0) {
        LogLine(log, L"SKIP path too long: %ls", file_name);
        return;
    }
    SetLastError(0);
    module = LoadLibraryExW(path, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
    error = GetLastError();
    if (module != NULL) {
        LogLine(log, L"LOADED  %ls  (HMODULE 0x%p)", path, (void *)module);
    } else {
        LogLine(log, L"FAILED  %ls  (LoadLibraryExW error %lu)", path, error);
    }
}

static void ScanAsiDirectory(const wchar_t *directory, HANDLE log, int depth)
{
    wchar_t pattern[MAX_WIDE_PATH];
    WIN32_FIND_DATAW fd;
    HANDLE find;

    if (depth > MAX_MOD_DEPTH) return;
    if (swprintf(pattern, MAX_WIDE_PATH, L"%ls\\*.asi", directory) < 0) return;
    find = FindFirstFileW(pattern, &fd);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
                LoadOneAsi(directory, fd.cFileName, log);
            }
        } while (FindNextFileW(find, &fd));
        FindClose(find);
    }

    if (depth == MAX_MOD_DEPTH) return;
    if (swprintf(pattern, MAX_WIDE_PATH, L"%ls\\*", directory) < 0) return;
    find = FindFirstFileW(pattern, &fd);
    if (find == INVALID_HANDLE_VALUE) return;
    do {
        wchar_t subdir[MAX_WIDE_PATH];
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) continue;
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) continue;
        if (swprintf(subdir, MAX_WIDE_PATH, L"%ls\\%ls", directory, fd.cFileName) > 0) {
            wchar_t subdir_real[MAX_WIDE_PATH];
            DWORD n = GetFullPathNameW(subdir, MAX_WIDE_PATH, subdir_real, NULL);
            if (n > 0 && n < MAX_WIDE_PATH) {
                ScanAsiDirectory(subdir_real, log, depth + 1);
            }
        }
    } while (FindNextFileW(find, &fd));
    FindClose(find);
}

static DWORD WINAPI LoaderThread(LPVOID param)
{
    wchar_t exe_path[MAX_WIDE_PATH];
    wchar_t exe_dir[MAX_WIDE_PATH];
    wchar_t mods_dir[MAX_WIDE_PATH];
    wchar_t log_path[MAX_WIDE_PATH];
    wchar_t *slash;
    DWORD n;
    HANDLE log;
    DWORD attr;
    (void)param;

    /* Let the host finish its own loader work before we call LoadLibrary. */
    Sleep(1500);

    n = GetModuleFileNameW(NULL, exe_path, MAX_WIDE_PATH);
    if (n == 0 || n >= MAX_WIDE_PATH || !IsForzaExecutable(exe_path)) return 0;

    slash = wcsrchr(exe_path, L'\\');
    if (slash == NULL) return 0;
    *slash = 0;
    if (wcslen(exe_path) + 1 > MAX_WIDE_PATH) return 0;
    wmemcpy(exe_dir, exe_path, wcslen(exe_path) + 1);

    if (swprintf(mods_dir, MAX_WIDE_PATH, L"%ls\\FH4Mods", exe_dir) < 0) return 0;
    attr = GetFileAttributesW(mods_dir);
    if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY) == 0) {
        return 0;
    }
    if (swprintf(log_path, MAX_WIDE_PATH, L"%ls\\FH4ModsLoader.log", mods_dir) < 0) return 0;

    log = CreateFileW(log_path, FILE_APPEND_DATA | SYNCHRONIZE,
                      FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                      OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (log == INVALID_HANDLE_VALUE) return 0;
    if (SetFilePointer(log, 0, NULL, FILE_END) == INVALID_SET_FILE_POINTER &&
        GetLastError() != NO_ERROR) { /* harmless for append-only diagnostic file */ }
    {
        LARGE_INTEGER size;
        if (GetFileSizeEx(log, &size) && size.QuadPart == 0) {
            static const unsigned char bom[3] = { 0xEF, 0xBB, 0xBF };
            DWORD written;
            WriteFile(log, bom, 3, &written, NULL);
        }
    }

    LogLine(log, L"FH4Mods loader %ls — PID %lu", LOADER_VERSION, GetCurrentProcessId());
    LogLine(log, L"exe dir: %ls", exe_path);
    InitOnceExecuteOnce(&g_real_once, InitRealDirectInput, NULL, NULL);
    if (g_real_create != NULL)
        LogLine(log, L"system dinput8 forward: OK");
    else
        LogLine(log, L"system dinput8 forward: FAILED (error %lu)", g_real_init_error);

    LogLine(log, L"scanning %ls (max depth %d)", mods_dir, MAX_MOD_DEPTH);
    ScanAsiDirectory(mods_dir, log, 0);
    LogLine(log, L"scan complete");

    CloseHandle(log);
    return 0;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        HANDLE thread;
        DisableThreadLibraryCalls(module);
        thread = CreateThread(NULL, 0, LoaderThread, NULL, 0, NULL);
        if (thread != NULL) CloseHandle(thread);
    }
    return TRUE;
}
