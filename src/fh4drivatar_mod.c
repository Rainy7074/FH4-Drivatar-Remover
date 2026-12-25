#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <winver.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>

/*
 * FH4DrivatarControl 2.0.0 (in-game .asi)
 *
 * Only two 32-bit fields of EntityModel::FreeroamDrivatarComponent are
 * changed at runtime: MinDrivatarsForFreeroam (+0x108) and
 * MaxDrivatarsToAcquire (+0x158).  No game code, executable, save,
 * registry setting, Steam file or other game subsystem is modified.
 *
 * The module is loaded by the FH4Mods dinput8 loader.  It has no console and
 * is intentionally self-contained.  All messages go to the adjacent log file.
 */

#define MOD_VERSION L"2.0.0"
#define SUPPORTED_VERSION L"1.478.564.0"
#define RVA_PRIMARY_VTABLE 0x4ce42e0ULL
#define RVA_PRIMARY_FUNCTION 0x9587d0ULL
#define RVA_SECONDARY_VTABLE 0x4ce4350ULL
#define RVA_SECONDARY_FUNCTION 0x40ed070ULL
#define OFFSET_MIN_DRIVATARS 0x108ULL
#define OFFSET_MAX_DRIVATARS 0x158ULL
#define INITIAL_WAIT_MS 20000ULL
#define SCAN_INTERVAL_MS 5000ULL
#define DEEP_SCAN_AFTER_MS 180000ULL
#define SCAN_TIME_BUDGET_MS 2000ULL
#define LARGE_REGION_BYTES (64ULL * 1024ULL * 1024ULL)
#define SCAN_CHUNK 4U * 1024U * 1024U
#define MAX_WIDE_PATH 32768

typedef struct Config {
    BOOL start_enabled;
    wchar_t hotkey_text[128];
    int refresh_ms;
    BOOL require_version;
    BOOL verbose;
} Config;

typedef struct Hotkey {
    int vk;
    int modifiers; /* bit 0 Ctrl, bit 1 Alt, bit 2 Shift */
    BOOL valid;
} Hotkey;

static HMODULE g_self;
static HANDLE g_worker_thread;
static volatile LONG g_stop_requested;
static HANDLE g_log = INVALID_HANDLE_VALUE;
static wchar_t g_module_dir[MAX_WIDE_PATH];
static Config g_cfg;
static Hotkey g_hotkey;
static uintptr_t g_image_base;
static uintptr_t g_object;
static int g_original_min;
static int g_original_max;
static BOOL g_original_captured;
static BOOL g_have_object;
static BOOL g_enabled;
static BOOL g_key_was_down;
static ULONGLONG g_start_tick;
static ULONGLONG g_next_scan_tick;
static ULONGLONG g_last_scan_log_tick;
static uint64_t g_last_scan_bytes;
static BOOL g_deep_scan_done;
static int g_scan_attempts;

/* ---------- small UTF-8 diagnostic log ---------- */

static void WriteUtf8(HANDLE log, const wchar_t *text)
{
    char stack_buf[2048];
    char *buf = stack_buf;
    int needed;
    if (log == NULL || log == INVALID_HANDLE_VALUE || text == NULL) return;
    needed = WideCharToMultiByte(CP_UTF8, 0, text, -1, NULL, 0, NULL, NULL);
    if (needed <= 1) return;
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

static void LogLine(const wchar_t *fmt, ...)
{
    wchar_t body[1536];
    wchar_t line[1800];
    SYSTEMTIME st;
    va_list ap;

    if (g_log == NULL || g_log == INVALID_HANDLE_VALUE) return;
    body[0] = 0;
    va_start(ap, fmt);
    vswprintf(body, 1536, fmt, ap);
    va_end(ap);
    body[1535] = 0;
    GetLocalTime(&st);
    swprintf(line, 1800, L"[%04u-%02u-%02u %02u:%02u:%02u] %ls\r\n",
             st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, body);
    line[1799] = 0;
    WriteUtf8(g_log, line);
    FlushFileBuffers(g_log);
}

static void CopyWide(wchar_t *dst, size_t cap, const wchar_t *src)
{
    size_t n;
    if (cap == 0) return;
    if (src == NULL) { dst[0] = 0; return; }
    n = wcslen(src);
    if (n >= cap) n = cap - 1;
    wmemcpy(dst, src, n);
    dst[n] = 0;
}

/* ---------- config ---------- */

static BOOL ParseBool(const wchar_t *s, BOOL fallback)
{
    if (s == NULL) return fallback;
    if (_wcsicmp(s, L"1") == 0 || _wcsicmp(s, L"true") == 0 ||
        _wcsicmp(s, L"yes") == 0 || _wcsicmp(s, L"on") == 0) return TRUE;
    if (_wcsicmp(s, L"0") == 0 || _wcsicmp(s, L"false") == 0 ||
        _wcsicmp(s, L"no") == 0 || _wcsicmp(s, L"off") == 0) return FALSE;
    return fallback;
}

static wchar_t *Trim(wchar_t *s)
{
    wchar_t *end;
    while (*s != 0 && iswspace(*s)) s++;
    end = s + wcslen(s);
    while (end > s && iswspace(end[-1])) end--;
    *end = 0;
    return s;
}

static void LoadConfig(const wchar_t *path)
{
    HANDLE file;
    DWORD size = 0;
    DWORD got = 0;
    char *bytes = NULL;
    wchar_t *text = NULL;
    wchar_t *line;
    int wide_count;
    size_t start = 0;

    g_cfg.start_enabled = TRUE;
    CopyWide(g_cfg.hotkey_text, 128, L"F9");
    g_cfg.refresh_ms = 250;
    g_cfg.require_version = TRUE;
    g_cfg.verbose = TRUE;

    file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                       NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        LogLine(L"配置文件未找到，使用默认值: %ls", path);
        return;
    }
    size = GetFileSize(file, NULL);
    if (size == INVALID_FILE_SIZE || size > 256 * 1024) {
        CloseHandle(file);
        LogLine(L"配置文件过大或无法读取，使用默认值");
        return;
    }
    bytes = (char *)HeapAlloc(GetProcessHeap(), 0, (SIZE_T)size + 4);
    if (bytes == NULL) { CloseHandle(file); return; }
    if (!ReadFile(file, bytes, size, &got, NULL)) {
        HeapFree(GetProcessHeap(), 0, bytes);
        CloseHandle(file);
        LogLine(L"读取配置文件失败，使用默认值");
        return;
    }
    CloseHandle(file);
    bytes[got] = 0;
    if (got >= 3 && (unsigned char)bytes[0] == 0xEF &&
        (unsigned char)bytes[1] == 0xBB && (unsigned char)bytes[2] == 0xBF) start = 3;
    wide_count = MultiByteToWideChar(CP_UTF8, 0, bytes + start, (int)(got - start), NULL, 0);
    if (wide_count <= 0) {
        HeapFree(GetProcessHeap(), 0, bytes);
        LogLine(L"配置文件不是有效文本，使用默认值");
        return;
    }
    text = (wchar_t *)HeapAlloc(GetProcessHeap(), 0,
                                ((SIZE_T)wide_count + 1) * sizeof(wchar_t));
    if (text == NULL) {
        HeapFree(GetProcessHeap(), 0, bytes);
        return;
    }
    MultiByteToWideChar(CP_UTF8, 0, bytes + start, (int)(got - start),
                        text, wide_count);
    text[wide_count] = 0;
    HeapFree(GetProcessHeap(), 0, bytes);

    line = text;
    while (line != NULL && *line != 0) {
        wchar_t *next = wcschr(line, L'\n');
        wchar_t *eq;
        wchar_t *key;
        wchar_t *value;
        if (next != NULL) { *next = 0; next++; }
        while (*line != 0 && iswspace(*line)) line++;
        if (*line != 0 && *line != L';' && *line != L'#') {
            eq = wcschr(line, L'=');
            if (eq != NULL) {
                *eq = 0;
                key = Trim(line);
                value = Trim(eq + 1);
                if (_wcsicmp(key, L"StartEnabled") == 0) {
                    g_cfg.start_enabled = ParseBool(value, TRUE);
                } else if (_wcsicmp(key, L"ToggleHotkey") == 0) {
                    CopyWide(g_cfg.hotkey_text, 128, value);
                } else if (_wcsicmp(key, L"RefreshMs") == 0) {
                    wchar_t *endp = NULL;
                    long v = wcstol(value, &endp, 10);
                    if (endp != value) {
                        if (v < 100) v = 100;
                        if (v > 5000) v = 5000;
                        g_cfg.refresh_ms = (int)v;
                    }
                } else if (_wcsicmp(key, L"RequireVersion") == 0) {
                    g_cfg.require_version = ParseBool(value, TRUE);
                } else if (_wcsicmp(key, L"Verbose") == 0) {
                    g_cfg.verbose = ParseBool(value, TRUE);
                }
            }
        }
        line = next;
    }
    HeapFree(GetProcessHeap(), 0, text);
    LogLine(L"配置: StartEnabled=%d ToggleHotkey=%ls RefreshMs=%d RequireVersion=%d Verbose=%d",
            g_cfg.start_enabled, g_cfg.hotkey_text, g_cfg.refresh_ms,
            g_cfg.require_version, g_cfg.verbose);
}

static void ParseHotkey(const wchar_t *text)
{
    wchar_t copy[128];
    wchar_t *save = NULL;
    wchar_t *token;
    BOOL have_key = FALSE;

    g_hotkey.vk = -1;
    g_hotkey.modifiers = 0;
    g_hotkey.valid = FALSE;
    CopyWide(copy, 128, text);
    token = wcstok(copy, L"+", &save);
    while (token != NULL) {
        token = Trim(token);
        if (_wcsicmp(token, L"CTRL") == 0 || _wcsicmp(token, L"CONTROL") == 0) {
            g_hotkey.modifiers |= 1;
        } else if (_wcsicmp(token, L"ALT") == 0) {
            g_hotkey.modifiers |= 2;
        } else if (_wcsicmp(token, L"SHIFT") == 0) {
            g_hotkey.modifiers |= 4;
        } else if ((token[0] == L'F' || token[0] == L'f') && token[1] >= L'1' && token[1] <= L'9') {
            wchar_t *endp = NULL;
            long n = wcstol(token + 1, &endp, 10);
            if (endp != NULL && *endp == 0 && n >= 1 && n <= 12) {
                g_hotkey.vk = 0x70 + (int)n - 1;
                have_key = TRUE;
            }
        } else if (token[0] != 0 && token[1] == 0) {
            wchar_t c = token[0];
            if (c >= L'a' && c <= L'z') c = (wchar_t)(c - L'a' + L'A');
            if ((c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9')) {
                g_hotkey.vk = (int)c;
                have_key = TRUE;
            }
        }
        token = wcstok(NULL, L"+", &save);
    }
    g_hotkey.valid = have_key;
    if (!have_key && text[0] != 0)
        LogLine(L"警告: 无法识别 ToggleHotkey=%ls，热键已禁用", text);
}

/* ---------- process/memory helpers ---------- */

static BOOL ReadBytes(uintptr_t address, void *buffer, SIZE_T count)
{
    SIZE_T read = 0;
    if (address == 0) return FALSE;
    return ReadProcessMemory(GetCurrentProcess(), (LPCVOID)address, buffer, count, &read) &&
           read == count;
}

static BOOL ReadPointer(uintptr_t address, uintptr_t *value)
{
    return ReadBytes(address, value, sizeof(*value));
}

static BOOL ReadInt32(uintptr_t address, int *value)
{
    return ReadBytes(address, value, sizeof(*value));
}

static BOOL WriteInt32(uintptr_t address, int value)
{
    SIZE_T written = 0;
    return WriteProcessMemory(GetCurrentProcess(), (LPVOID)address,
                              &value, sizeof(value), &written) &&
           written == sizeof(value);
}

static BOOL IsReadableProtect(DWORD protect)
{
    DWORD p;
    if (protect & PAGE_GUARD) return FALSE;
    if (protect & PAGE_NOACCESS) return FALSE;
    p = protect & 0xFF;
    return p == PAGE_READONLY || p == PAGE_READWRITE || p == PAGE_WRITECOPY ||
           p == PAGE_EXECUTE_READ || p == PAGE_EXECUTE_READWRITE ||
           p == PAGE_EXECUTE_WRITECOPY;
}

static BOOL IsSupportedImageVersion(const wchar_t *exe_path, wchar_t *version_out,
                                    size_t version_cap)
{
    DWORD dummy = 0;
    DWORD size;
    void *block;
    VS_FIXEDFILEINFO *info = NULL;
    UINT info_len = 0;
    BOOL ok = FALSE;

    version_out[0] = 0;
    size = GetFileVersionInfoSizeW(exe_path, &dummy);
    if (size == 0) return FALSE;
    block = HeapAlloc(GetProcessHeap(), 0, size);
    if (block == NULL) return FALSE;
    if (GetFileVersionInfoW(exe_path, 0, size, block) &&
        VerQueryValueW(block, L"\\", (LPVOID *)&info, &info_len) &&
        info != NULL && info_len >= sizeof(VS_FIXEDFILEINFO)) {
        swprintf(version_out, version_cap, L"%u.%u.%u.%u",
                 HIWORD(info->dwFileVersionMS), LOWORD(info->dwFileVersionMS),
                 HIWORD(info->dwFileVersionLS), LOWORD(info->dwFileVersionLS));
        ok = (_wcsicmp(version_out, SUPPORTED_VERSION) == 0);
    }
    HeapFree(GetProcessHeap(), 0, block);
    return ok;
}

static BOOL ValidateImage(uintptr_t base)
{
    uintptr_t p1, p2;
    if (!ReadPointer(base + (uintptr_t)RVA_PRIMARY_VTABLE, &p1) ||
        p1 != base + (uintptr_t)RVA_PRIMARY_FUNCTION) return FALSE;
    if (!ReadPointer(base + (uintptr_t)RVA_SECONDARY_VTABLE, &p2) ||
        p2 != base + (uintptr_t)RVA_SECONDARY_FUNCTION) return FALSE;
    return TRUE;
}

static BOOL IsObjectCandidate(uintptr_t address)
{
    uintptr_t p1, p2;
    if (address == 0) return FALSE;
    if (!ReadPointer(address, &p1)) return FALSE;
    if (p1 != g_image_base + (uintptr_t)RVA_PRIMARY_VTABLE) return FALSE;
    if (!ReadPointer(address + 0x10, &p2)) return FALSE;
    if (p2 != g_image_base + (uintptr_t)RVA_SECONDARY_VTABLE) return FALSE;
    return TRUE;
}

static BOOL ReadCountsAt(uintptr_t address, int *min, int *max)
{
    int a = 0, b = 0;
    if (!IsObjectCandidate(address)) return FALSE;
    if (!ReadInt32(address + (uintptr_t)OFFSET_MIN_DRIVATARS, &a)) return FALSE;
    if (!ReadInt32(address + (uintptr_t)OFFSET_MAX_DRIVATARS, &b)) return FALSE;
    *min = a;
    *max = b;
    return TRUE;
}

typedef struct RegionInfo {
    uintptr_t base;
    SIZE_T size;
} RegionInfo;

static int __cdecl CompareRegionSizeDesc(const void *a, const void *b)
{
    const RegionInfo *ra = (const RegionInfo *)a;
    const RegionInfo *rb = (const RegionInfo *)b;
    if (ra->size > rb->size) return -1;
    if (ra->size < rb->size) return 1;
    return 0;
}

static BOOL CollectRegions(RegionInfo **out_regions, size_t *out_count)
{
    SYSTEM_INFO si;
    uintptr_t address;
    uintptr_t maximum;
    RegionInfo *regions = NULL;
    size_t count = 0;
    size_t capacity = 1024;

    GetSystemInfo(&si);
    address = (uintptr_t)si.lpMinimumApplicationAddress;
    maximum = (uintptr_t)si.lpMaximumApplicationAddress;
    regions = (RegionInfo *)HeapAlloc(GetProcessHeap(), 0, capacity * sizeof(RegionInfo));
    if (regions == NULL) return FALSE;

    while (address < maximum) {
        MEMORY_BASIC_INFORMATION mbi;
        uintptr_t base;
        SIZE_T size;
        uintptr_t next;
        if (VirtualQuery((LPCVOID)address, &mbi, sizeof(mbi)) == 0) break;
        base = (uintptr_t)mbi.BaseAddress;
        size = (SIZE_T)mbi.RegionSize;
        if (size == 0) break;
        if (mbi.State == MEM_COMMIT && mbi.Type == MEM_PRIVATE &&
            IsReadableProtect(mbi.Protect)) {
            if (count == capacity) {
                size_t new_capacity = capacity * 2;
                RegionInfo *grown = (RegionInfo *)HeapReAlloc(
                    GetProcessHeap(), 0, regions, new_capacity * sizeof(RegionInfo));
                if (grown == NULL) {
                    HeapFree(GetProcessHeap(), 0, regions);
                    return FALSE;
                }
                regions = grown;
                capacity = new_capacity;
            }
            regions[count].base = base;
            regions[count].size = size;
            count++;
        }
        next = base + size;
        if (next <= address) break;
        address = next;
    }

    if (count > 1) qsort(regions, count, sizeof(RegionInfo), CompareRegionSizeDesc);
    *out_regions = regions;
    *out_count = count;
    return TRUE;
}

/* Find the single FreeroamDrivatarComponent object.  Regions are scanned from
 * largest to smallest, as the external v1 scanner did.  min_region_size lets
 * the caller scan only the large allocations first and avoid multi-gigabyte
 * sweeps while the game is still loading. */
static BOOL FindObject(uintptr_t *found_address, uint64_t *scanned_bytes,
                       SIZE_T min_region_size, BOOL *timed_out, ULONGLONG budget_ms)
{
    RegionInfo *regions = NULL;
    size_t count = 0;
    size_t r;
    uint8_t *buffer;
    const SIZE_T chunk = SCAN_CHUNK;
    uintptr_t buffer_start;
    uintptr_t buffer_end;
    uintptr_t expected_primary = g_image_base + (uintptr_t)RVA_PRIMARY_VTABLE;
    uint64_t scanned = 0;
    BOOL found = FALSE;
    ULONGLONG scan_started = GetTickCount64();

    *scanned_bytes = 0;
    *timed_out = FALSE;
    if (!CollectRegions(&regions, &count)) return FALSE;
    buffer = (uint8_t *)VirtualAlloc(NULL, chunk, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (buffer == NULL) {
        HeapFree(GetProcessHeap(), 0, regions);
        return FALSE;
    }
    buffer_start = (uintptr_t)buffer;
    buffer_end = buffer_start + chunk;

    for (r = 0; r < count; r++) {
        SIZE_T region_size = regions[r].size;
        uintptr_t region_base = regions[r].base;
        size_t offset;
        if (region_size < min_region_size) break; /* sorted largest first */
        if (GetTickCount64() - scan_started >= budget_ms) { *timed_out = TRUE; goto done; }

        offset = 0;
        while (offset < region_size) {
            SIZE_T want = (SIZE_T)(region_size - offset);
            SIZE_T got = 0;
            size_t i;
            uintptr_t chunk_address;
            if (GetTickCount64() - scan_started >= budget_ms) { *timed_out = TRUE; goto done; }
            if (want > chunk) want = chunk;
            chunk_address = region_base + offset;
            if (!(chunk_address < buffer_end && chunk_address + want > buffer_start)) {
                if (!ReadProcessMemory(GetCurrentProcess(), (LPCVOID)chunk_address,
                                       buffer, want, &got)) break;
                scanned += (uint64_t)got;
                if (got < sizeof(uintptr_t)) break;
                for (i = 0; i + sizeof(uintptr_t) <= got; i += sizeof(uintptr_t)) {
                    uintptr_t candidate;
                    uintptr_t value;
                    memcpy(&value, buffer + i, sizeof(value));
                    if (value != expected_primary) continue;
                    candidate = chunk_address + i;
                    if (candidate >= buffer_start && candidate < buffer_end) continue;
                    if (IsObjectCandidate(candidate)) {
                        *found_address = candidate;
                        found = TRUE;
                        goto done;
                    }
                }
                if (got < want) break;
            }
            offset += want;
        }
    }

done:
    VirtualFree(buffer, 0, MEM_RELEASE);
    HeapFree(GetProcessHeap(), 0, regions);
    *scanned_bytes = scanned;
    return found;
}

/* ---------- apply / restore ---------- */

static void ApplyZero(const wchar_t *reason)
{
    int min = 0, max = 0;
    if (!g_have_object || !IsObjectCandidate(g_object)) {
        LogLine(L"应用失败: 对象无效 (%ls)", reason);
        return;
    }
    if (!WriteInt32(g_object + (uintptr_t)OFFSET_MIN_DRIVATARS, 0) ||
        !WriteInt32(g_object + (uintptr_t)OFFSET_MAX_DRIVATARS, 0)) {
        LogLine(L"写入 0 失败 (%ls, GetLastError=%lu)", reason, GetLastError());
        return;
    }
    if (ReadCountsAt(g_object, &min, &max))
        LogLine(L"已应用 (%ls): MinDrivatarsForFreeroam=%d, MaxDrivatarsToAcquire=%d",
                reason, min, max);
    else
        LogLine(L"已写入 0，但读回失败 (%ls)", reason);
}

static void RestoreOriginal(const wchar_t *reason)
{
    int min = 0, max = 0;
    if (!g_have_object || !IsObjectCandidate(g_object)) {
        LogLine(L"恢复跳过: 对象无效 (%ls)", reason);
        return;
    }
    if (!g_original_captured) {
        LogLine(L"恢复跳过: 没有原始值 (%ls)", reason);
        return;
    }
    if (!WriteInt32(g_object + (uintptr_t)OFFSET_MIN_DRIVATARS, g_original_min) ||
        !WriteInt32(g_object + (uintptr_t)OFFSET_MAX_DRIVATARS, g_original_max)) {
        LogLine(L"恢复原值失败 (%ls, GetLastError=%lu)", reason, GetLastError());
        return;
    }
    if (ReadCountsAt(g_object, &min, &max))
        LogLine(L"已恢复原值 (%ls): MinDrivatarsForFreeroam=%d, MaxDrivatarsToAcquire=%d",
                reason, min, max);
    else
        LogLine(L"已恢复原值 (%ls)，但读回失败", reason);
}

static BOOL HotkeyEvent(void)
{
    SHORT state;
    if (!g_hotkey.valid || g_hotkey.vk < 0) return FALSE;
    state = GetAsyncKeyState(g_hotkey.vk);
    /* High bit = currently held. Low bit = pressed since the previous call.
       Using both catches a quick tap that falls between two 250 ms polls. */
    if ((state & 0x8001) == 0) return FALSE;
    if (((GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0) != ((g_hotkey.modifiers & 1) != 0)) return FALSE;
    if (((GetAsyncKeyState(VK_MENU) & 0x8000) != 0) != ((g_hotkey.modifiers & 2) != 0)) return FALSE;
    if (((GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0) != ((g_hotkey.modifiers & 4) != 0)) return FALSE;
    return TRUE;
}

static void Toggle(void)
{
    g_enabled = !g_enabled;
    LogLine(L"热键 %ls: 切换为 %ls", g_cfg.hotkey_text, g_enabled ? L"启用" : L"关闭");
    if (g_enabled) {
        if (g_have_object) ApplyZero(L"热键启用");
    } else {
        if (g_have_object) RestoreOriginal(L"热键关闭");
    }
}

static void OnComponentFound(uintptr_t address, int original_min, int original_max,
                             uint64_t scanned_bytes, unsigned long elapsed_ms)
{
    g_object = address;
    g_have_object = TRUE;
    if (!g_original_captured) {
        g_original_min = original_min;
        g_original_max = original_max;
        g_original_captured = TRUE;
    }
    LogLine(L"已定位 FreeroamDrivatarComponent: %p; 现字段 Min=%d, Max=%d; 原始值 Min=%d, Max=%d (扫描 %lu KB, %lu ms)",
            (void *)address, original_min, original_max, g_original_min, g_original_max,
            (unsigned long)(scanned_bytes / 1024ULL), elapsed_ms);
    if (g_enabled) ApplyZero(L"自动");
    else LogLine(L"StartEnabled=0: 当前不写入，按热键启用");
}

static void OnComponentLost(void)
{
    LogLine(L"FreeroamDrivatarComponent 地址已失效，将重新定位");
    g_have_object = FALSE;
    g_object = 0;
    g_next_scan_tick = 0;
}

/* ---------- worker ---------- */

static DWORD WINAPI ModThread(LPVOID param)
{
    wchar_t exe_path[MAX_WIDE_PATH];
    wchar_t version_text[64];
    wchar_t log_path[MAX_WIDE_PATH];
    wchar_t config_path[MAX_WIDE_PATH];
    DWORD n;
    wchar_t *slash;
    LARGE_INTEGER file_size;
    (void)param;

    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);

    /* Let the loader and the host finish startup before touching memory. */
    Sleep(2000);

    n = GetModuleFileNameW(g_self, exe_path, MAX_WIDE_PATH);
    if (n == 0 || n >= MAX_WIDE_PATH) return 0;
    slash = wcsrchr(exe_path, L'\\');
    if (slash == NULL) return 0;
    *slash = 0;
    if (wcslen(exe_path) + 1 > MAX_WIDE_PATH) return 0;
    wmemcpy(g_module_dir, exe_path, wcslen(exe_path) + 1);

    if (swprintf(log_path, MAX_WIDE_PATH, L"%ls\\FH4DrivatarControl.log", g_module_dir) < 0) return 0;
    g_log = CreateFileW(log_path, FILE_APPEND_DATA | SYNCHRONIZE,
                        FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                        OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (g_log == INVALID_HANDLE_VALUE) return 0;
    if (GetFileSizeEx(g_log, &file_size) && file_size.QuadPart == 0) {
        static const unsigned char bom[3] = { 0xEF, 0xBB, 0xBF };
        DWORD written;
        WriteFile(g_log, bom, 3, &written, NULL);
    }

    LogLine(L"FH4DrivatarControl %ls — 游戏内模式，PID %lu", MOD_VERSION, GetCurrentProcessId());

    if (swprintf(config_path, MAX_WIDE_PATH, L"%ls\\FH4DrivatarControl.ini", g_module_dir) < 0) return 0;
    LoadConfig(config_path);
    ParseHotkey(g_cfg.hotkey_text);
    g_enabled = g_cfg.start_enabled;

    n = GetModuleFileNameW(NULL, exe_path, MAX_WIDE_PATH);
    if (n == 0 || n >= MAX_WIDE_PATH) {
        LogLine(L"无法获取主程序路径，退出");
        CloseHandle(g_log); g_log = INVALID_HANDLE_VALUE;
        return 0;
    }
    {
        BOOL version_ok = IsSupportedImageVersion(exe_path, version_text, 64);
        LogLine(L"游戏文件版本: %ls (%ls)", version_text[0] ? version_text : L"未知",
                version_ok ? L"符合" : L"不符合");
        if (!version_ok && g_cfg.require_version) {
            LogLine(L"版本不是 %ls 且 RequireVersion=1: 不扫描、不写入", SUPPORTED_VERSION);
            CloseHandle(g_log); g_log = INVALID_HANDLE_VALUE;
            return 0;
        }
    }

    g_image_base = (uintptr_t)GetModuleHandleW(NULL);
    if (g_image_base == 0 || !ValidateImage(g_image_base)) {
        LogLine(L"图片签名校验失败: 不扫描、不写入（游戏版本或文件与已验证版本不同）");
        CloseHandle(g_log); g_log = INVALID_HANDLE_VALUE;
        return 0;
    }
    LogLine(L"图片签名校验通过; 模块基址 %p", (void *)g_image_base);

    g_start_tick = GetTickCount64();
    g_next_scan_tick = 0;
    g_last_scan_log_tick = 0;

    while (InterlockedCompareExchange(&g_stop_requested, 0, 0) == 0) {
        ULONGLONG now = GetTickCount64();

        if (g_have_object && !IsObjectCandidate(g_object)) OnComponentLost();

        if (!g_have_object) {
            ULONGLONG since_start = now - g_start_tick;
            if (since_start >= INITIAL_WAIT_MS &&
                (g_next_scan_tick == 0 || now >= g_next_scan_tick)) {
                ULONGLONG scan_start = GetTickCount64();
                uintptr_t found = 0;
                uint64_t scanned = 0;
                BOOL was_deep = FALSE;
                BOOL found_now;
                BOOL timed_out = FALSE;
                BOOL deep_timed_out = FALSE;
                BOOL any_timeout;
                g_scan_attempts++;
                found_now = FindObject(&found, &scanned, LARGE_REGION_BYTES,
                                       &timed_out, SCAN_TIME_BUDGET_MS);
                if (!found_now && !g_deep_scan_done && since_start >= DEEP_SCAN_AFTER_MS) {
                    uint64_t deep_scanned = 0;
                    g_deep_scan_done = TRUE;
                    was_deep = TRUE;
                    LogLine(L"大内存区暂未命中，执行一次全候选区扫描...");
                    found_now = FindObject(&found, &deep_scanned, 0,
                                           &deep_timed_out, 5000ULL);
                    scanned += deep_scanned;
                }
                any_timeout = timed_out || deep_timed_out;
                g_next_scan_tick = GetTickCount64() + SCAN_INTERVAL_MS +
                                   (any_timeout ? 5000ULL : 0ULL);
                if (found_now) {
                    int min = 0, max = 0;
                    ULONGLONG elapsed = GetTickCount64() - scan_start;
                    if (ReadCountsAt(found, &min, &max)) {
                        OnComponentFound(found, min, max, scanned, (unsigned long)elapsed);
                    } else {
                        LogLine(L"找到候选对象但读字段失败: %p", (void *)found);
                    }
                } else {
                    g_last_scan_bytes = scanned;
                    if (g_cfg.verbose && (g_scan_attempts <= 2 || g_last_scan_log_tick == 0 ||
                        now - g_last_scan_log_tick >= 60000)) {
                        LogLine(L"尚未找到 FreeroamDrivatarComponent（%ls扫描 %lu KB，第 %d 次%ls）；请进入离线单人自由漫游",
                                was_deep ? L"全量" : L"大区", (unsigned long)(scanned / 1024ULL),
                                g_scan_attempts, any_timeout ? L"，超过时间预算已中止" : L"");
                        g_last_scan_log_tick = now;
                    }
                }
            }
        } else if (g_enabled) {
            int min = 0, max = 0;
            if (ReadCountsAt(g_object, &min, &max)) {
                if (min != 0 || max != 0) {
                    LogLine(L"检测到字段被游戏改回 Min=%d, Max=%d，重新置 0", min, max);
                    ApplyZero(L"纠偏");
                }
            } else {
                OnComponentLost();
            }
        }

        {
            BOOL event_now = HotkeyEvent();
            BOOL down_now = (g_hotkey.valid && g_hotkey.vk >= 0 &&
                             (GetAsyncKeyState(g_hotkey.vk) & 0x8000) != 0);
            if (event_now && !g_key_was_down) Toggle();
            g_key_was_down = down_now;
        }

        Sleep((DWORD)g_cfg.refresh_ms);
    }

    if (g_enabled && g_have_object) RestoreOriginal(L"退出");
    LogLine(L"游戏内线程结束，已退出");
    if (g_log != INVALID_HANDLE_VALUE) { CloseHandle(g_log); g_log = INVALID_HANDLE_VALUE; }
    return 0;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved)
{
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = module;
        DisableThreadLibraryCalls(module);
        g_worker_thread = CreateThread(NULL, 0, ModThread, NULL, 0, NULL);
    } else if (reason == DLL_PROCESS_DETACH) {
        if (reserved == NULL) {
            InterlockedExchange(&g_stop_requested, 1);
            if (g_worker_thread != NULL) {
                WaitForSingleObject(g_worker_thread, 5000);
                CloseHandle(g_worker_thread);
                g_worker_thread = NULL;
            }
        }
    }
    return TRUE;
}
