// Which of the runners' windows the loader injects into on its own.
#include "process_windows.hpp"

#include <cstdio>

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #expr); return 1; } } while (false)

namespace {

process_windows::Target target(const wchar_t* path) {
    process_windows::Target made;
    made.path = path;
    made.process_name = std::filesystem::path(path).filename().wstring();
    return made;
}

bool injects(const wchar_t* path) { return process_windows::is_auto_attach_runner(target(path)); }
bool known(const wchar_t* path) { return process_windows::is_known_runner(target(path).process_name); }

// Whether the loader lists a window of this process with that class. The window has the game's title, stays
// off the screen and never takes the focus.
bool lists_window_of_class(const wchar_t* class_name) {
    WNDCLASSW cls{};
    cls.lpfnWndProc = DefWindowProcW;
    cls.hInstance = GetModuleHandleW(nullptr);
    cls.lpszClassName = class_name;
    if (!RegisterClassW(&cls)) return false;
    const HWND window = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, class_name, L"Grand Theft Auto VI",
        WS_POPUP, -32000, -32000, 200, 100, nullptr, nullptr, cls.hInstance, nullptr);
    ShowWindow(window, SW_SHOWNOACTIVATE);
    std::vector<process_windows::Target> targets;
    process_windows::collect_window(window, reinterpret_cast<LPARAM>(&targets));
    DestroyWindow(window);
    return targets.size() == 1 && targets.front().window == window;
}

} // namespace

int main() {
    CHECK(injects(L"D:\\Games\\vodka\\vodka.exe") && injects(L"D:\\Games\\Tequila.exe"));
    CHECK(injects(L"D:\\Games\\Tequila\\native\\tequila.exe"));
    // Darner's launcher and its classic mode have the name of the native game, but not its folder.
    CHECK(injects(L"D:\\Games\\Darner\\native\\darner.exe") && injects(L"D:\\Games\\Darner\\Native\\DARNER.EXE"));
    CHECK(!injects(L"D:\\Games\\Darner\\darner.exe") && !injects(L"D:\\native\\Darner\\darner.exe"));
    CHECK(!injects(L"D:\\Games\\Darner\\native\\darner-native.exe") && !injects(L"darner.exe") && !injects(L""));
    CHECK(!injects(L"D:\\Games\\larp.exe") && !injects(L"C:\\Windows\\native\\explorer.exe"));

    CHECK(known(L"D:\\Games\\Darner\\darner.exe") && known(L"D:\\Games\\larp.exe") && known(L"victory.exe"));
    CHECK(!known(L"C:\\Windows\\explorer.exe") && !known(L"D:\\Games\\Darner\\darner-native.exe"));

    CHECK(process_windows::is_waiting_window(L"hustler-waiting") && process_windows::is_waiting_window(L"tequila-waiting"));
    CHECK(!process_windows::is_waiting_window(L"Americas") && !process_windows::is_waiting_window(L""));
    CHECK(!lists_window_of_class(L"hustler-waiting") && !lists_window_of_class(L"tequila-waiting"));
    CHECK(lists_window_of_class(L"gta6trainer-test-game"));
    std::puts("The loader picks the game's own window, not a launcher's.");
    return 0;
}
