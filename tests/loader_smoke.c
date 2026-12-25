#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <unknwn.h>
#include <stdio.h>

__declspec(dllimport) HRESULT WINAPI DirectInput8Create(
    HINSTANCE hinst, DWORD dwVersion, const IID *riidltf,
    LPVOID *ppvOut, LPUNKNOWN punkOuter);

static const IID IID_IDirectInput8A_TEST =
    { 0xBF798030, 0x483A, 0x4DA2, { 0xAA, 0x99, 0x5D, 0x64, 0xED, 0x36, 0x97, 0x00 } };

int main(void)
{
    wchar_t path[MAX_PATH];
    HMODULE mod = GetModuleHandleW(L"dinput8.dll");
    void *di = NULL;
    HRESULT hr;
    DWORD n = GetModuleFileNameW(mod, path, MAX_PATH);
    if (n == 0) wcscpy(path, L"<unknown>");
    printf("dinput8 loaded from: %ls\n", path);
    printf("proxy exports DirectInput8Create and forwards to system DLL...\n");
    hr = DirectInput8Create(GetModuleHandleW(NULL), 0x0800,
                            &IID_IDirectInput8A_TEST, &di, NULL);
    printf("DirectInput8Create hr=0x%08lX object=%p\n",
           (unsigned long)hr, di);
    fflush(stdout);
    Sleep(6000);
    printf("smoke process exiting\n");
    return (hr == S_OK && di != NULL) ? 0 : 2;
}
