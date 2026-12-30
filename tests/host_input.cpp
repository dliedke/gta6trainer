// The keys the native builds of Tequila, Darner and Suspect read: up while the menu is in front, untouched otherwise
// and afterwards.
//   host_input <tequila_native.dll, darner_native.dll or suspect_native.dll>
#include "host_input.hpp"
#include "logger.hpp"

#include <windows.h>

#include <cstdio>
#include <string_view>

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #expr); return 1; } } while (false)

void gta6master_log::write(std::string_view message) {
    std::printf("log: %.*s\n", static_cast<int>(message.size()), message.data());
}

namespace {

constexpr WORD unused_key = 0xE8;  // No keyboard has it and no program listens to it.

void press(bool down) {
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = unused_key;
    input.ki.dwFlags = down ? 0 : KEYEVENTF_KEYUP;
    SendInput(1, &input, sizeof(input));
    for (int i = 0; i < 50 && ((GetAsyncKeyState(unused_key) & 0x8000) != 0) != down; ++i) Sleep(10);
}

template <typename Function>
Function find(HMODULE module, const char* name) {
    return reinterpret_cast<Function>(reinterpret_cast<void*>(GetProcAddress(module, name)));
}

// Another mod that hooks the same import, as ViceHook does.
void** g_import{};
int g_asked{};
SHORT WINAPI other_mod(int key) {
    ++g_asked;
    return GetAsyncKeyState(key);
}
void put(void* function) {
    DWORD old{};
    VirtualProtect(g_import, sizeof(void*), PAGE_READWRITE, &old);
    *g_import = function;
    VirtualProtect(g_import, sizeof(void*), old, &old);
}

int check_other_mod(SHORT (*read_key)(int)) {
    void* const function = *g_import;
    void* const other = reinterpret_cast<void*>(&other_mod);
    const HWND desktop = GetDesktopWindow();  // never in front
    put(other);
    CHECK(host_input::install(desktop) && *g_import != other && *g_import != function);
    read_key(unused_key);
    CHECK(g_asked == 1);  // it is still asked
    CHECK(host_input::uninstall() && *g_import == other);
    read_key(unused_key);
    CHECK(g_asked == 2);
    // It leaves while the trainer is there.
    CHECK(host_input::install(desktop));
    put(function);
    CHECK(host_input::uninstall() && *g_import == function);
    read_key(unused_key);
    CHECK(g_asked == 2);
    // It comes after the trainer: its hook stays, and the DLL is told not to leave.
    CHECK(host_input::install(desktop));
    put(other);
    CHECK(!host_input::uninstall() && *g_import == other);
    put(function);
    return 0;
}

int check(SHORT (*read_key)(int), HWND (*read_foreground)()) {
    const HWND front = GetForegroundWindow();
    const HWND other = GetDesktopWindow();
    const bool usable = front && GetAsyncKeyState(unused_key) & 0x8000;
    if (!usable) std::puts("No key can be pressed here (locked screen or no desktop); only the hook itself is checked.");
    const auto down = [&] { return (read_key(unused_key) & 0x8000) != 0; };

    CHECK(!usable || down());
    CHECK(host_input::install(other) && host_input::install(other));
    CHECK(!usable || GetForegroundWindow() != front || down());  // the game is in front
    CHECK(host_input::uninstall() && host_input::uninstall());
    CHECK(!usable || down());

    CHECK(host_input::install(front ? front : other));
    CHECK(!usable || GetForegroundWindow() != front || !down());  // the menu is in front
    // The controllers are only read while the runner sees a window of its own in front.
    CHECK(!usable || GetForegroundWindow() != front || read_foreground() == front);
    CHECK(host_input::uninstall());
    CHECK(!usable || down());
    return 0;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    CHECK(argc > 1);
    const HMODULE reader = LoadLibraryW(argv[1]);
    CHECK(reader);
    const auto read_key = find<SHORT (*)(int)>(reader, "read_key");
    const auto read_foreground = find<HWND (*)()>(reader, "read_foreground");
    const auto key_import = find<void** (*)()>(reader, "key_import");
    CHECK(read_key && read_foreground && key_import && (g_import = key_import()) != nullptr);
    CHECK(check_other_mod(read_key) == 0);
    press(true);
    const int result = check(read_key, read_foreground);
    press(false);
    if (!result) std::puts("The menu keeps the keys from the native build, and gives them back.");
    return result;
}
