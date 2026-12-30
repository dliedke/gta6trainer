#pragma once

#include <windows.h>
#include <filesystem>
#include <algorithm>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace process_windows {

struct Target {
    DWORD pid{};
    HWND window{};
    std::wstring path;
    std::wstring process_name;
    std::wstring title;
    LONG64 area{};
};

inline bool has_americas_title(const std::wstring& title) noexcept {
    constexpr std::wstring_view preferred = L"Americas";
    if (title.size() < preferred.size()) return false;
    for (std::size_t offset = 0; offset <= title.size() - preferred.size(); ++offset) {
        if (CompareStringOrdinal(title.data() + offset, static_cast<int>(preferred.size()),
                preferred.data(), static_cast<int>(preferred.size()), TRUE) == CSTR_EQUAL) return true;
    }
    return false;
}

inline bool same_name(const std::wstring& left, const wchar_t* right) noexcept {
    return CompareStringOrdinal(left.c_str(), -1, right, -1, TRUE) == CSTR_EQUAL;
}

// Known runner executables: vodka (larp), its fork Tequila, VIctory, Darner, and Suspect Native.
inline bool is_known_runner(const std::wstring& process_name) noexcept {
    for (const wchar_t* name : {L"vodka.exe", L"tequila.exe", L"larp.exe", L"victory.exe", L"darner.exe",
                                L"suspect-native.exe"}) {
        if (same_name(process_name, name)) return true;
    }
    return false;
}

// Darner's native mode runs the game in a program of its own, native\darner.exe. The launcher that makes
// it, which can take minutes, has the same name and windows too, but never this folder.
inline bool is_native_darner(const std::wstring& path) {
    const std::filesystem::path file(path);
    return same_name(file.filename().wstring(), L"darner.exe") &&
        same_name(file.parent_path().filename().wstring(), L"native");
}

// Suspect Native, which is made from Darner, does the same with suspect-native.exe. Its launcher keeps the
// program that starts the game in a folder "native" too, so only the DLL next to the game's own tells them apart.
inline bool is_native_suspect(const std::wstring& path) {
    const std::filesystem::path file(path);
    std::error_code ignored;
    return same_name(file.filename().wstring(), L"suspect-native.exe") &&
        std::filesystem::exists(file.parent_path() / L"suspect_native.dll", ignored);
}

// The runners the loader injects into on its own. Darner's classic mode is none of them: it replaces the
// start of the game's script update, so the trainer could not start there.
inline bool is_auto_attach_runner(const Target& target) {
    return same_name(target.process_name, L"vodka.exe") || same_name(target.process_name, L"tequila.exe") ||
        is_native_darner(target.path) || is_native_suspect(target.path);
}

// The native modes show a window of this class while they prepare shaders, for minutes, in the process that
// runs the game afterwards. It has the game's title, but the game has not begun: the runner's own hooks are
// not in place yet, and when the trainer hooks the same functions first, the runner goes without its own.
inline bool is_waiting_window(const wchar_t* class_name) noexcept {
    for (const wchar_t* name : {L"tequila-waiting", L"hustler-waiting" /* Darner's */, L"suspect-waiting"}) {
        if (CompareStringOrdinal(class_name, -1, name, -1, TRUE) == CSTR_EQUAL) return true;
    }
    return false;
}

inline std::wstring process_path(HANDLE process) {
    std::wstring path(32768, L'\0');
    DWORD size = static_cast<DWORD>(path.size());
    if (!QueryFullProcessImageNameW(process, 0, path.data(), &size)) return {};
    path.resize(size);
    return path;
}

inline BOOL CALLBACK collect_window(HWND window, LPARAM param) {
    if (!IsWindowVisible(window) || !GetWindowTextLengthW(window) ||
        GetWindow(window, GW_OWNER)) return TRUE;
    wchar_t class_name[256]{};
    if (GetClassNameW(window, class_name, 256) && is_waiting_window(class_name)) return TRUE;

    DWORD pid{};
    GetWindowThreadProcessId(window, &pid);
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return TRUE;
    const auto path = process_path(process);
    USHORT process_machine{}, native_machine{};
    const bool supported_architecture = IsWow64Process2(process, &process_machine, &native_machine) &&
        process_machine == IMAGE_FILE_MACHINE_UNKNOWN && native_machine == IMAGE_FILE_MACHINE_AMD64;
    CloseHandle(process);
    if (path.empty() || !supported_architecture) return TRUE;

    wchar_t title[512]{};
    GetWindowTextW(window, title, 512);
    RECT bounds{};
    if (!GetClientRect(window, &bounds) || bounds.right <= 0 || bounds.bottom <= 0) return TRUE;
    const auto area = static_cast<LONG64>(bounds.right) * bounds.bottom;
    const auto process_name = std::filesystem::path(path).filename().wstring();
    auto& targets = *reinterpret_cast<std::vector<Target>*>(param);
    for (auto& existing : targets) {
        if (existing.pid != pid) continue;
        const bool preferred = has_americas_title(title);
        const bool existing_preferred = has_americas_title(existing.title);
        if ((preferred && !existing_preferred) ||
            (preferred == existing_preferred && existing.area < area))
            existing = Target{pid, window, path, process_name, title, area};
        return TRUE;
    }
    targets.push_back(Target{pid, window, path, process_name, title, area});
    return TRUE;
}

inline std::vector<Target> find_targets() {
    std::vector<Target> targets;
    EnumWindows(collect_window, reinterpret_cast<LPARAM>(&targets));
    std::stable_sort(targets.begin(), targets.end(), [](const Target& left, const Target& right) {
        const bool left_runner = is_known_runner(left.process_name);
        const bool right_runner = is_known_runner(right.process_name);
        if (left_runner != right_runner) return left_runner;
        const bool left_preferred = has_americas_title(left.title);
        const bool right_preferred = has_americas_title(right.title);
        if (left_preferred != right_preferred) return left_preferred;
        if (left.area != right.area) return left.area > right.area;
        return left.pid < right.pid;
    });
    return targets;
}

} // namespace process_windows
