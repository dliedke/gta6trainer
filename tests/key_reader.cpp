// Stands in for tequila_native.dll, darner_native.dll and suspect_native.dll, the parts of the native builds that read the keys.
#include <windows.h>

extern "C" void* __imp_GetAsyncKeyState;

extern "C" __declspec(dllexport) SHORT read_key(int key) { return GetAsyncKeyState(key); }
extern "C" __declspec(dllexport) HWND read_foreground() { return GetForegroundWindow(); }
// Where the address of GetAsyncKeyState is kept, for a mod that puts its own there.
extern "C" __declspec(dllexport) void** key_import() { return &__imp_GetAsyncKeyState; }
