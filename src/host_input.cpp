#include "host_input.hpp"

#include "logger.hpp"

#include <atomic>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace host_input {
namespace {

using ForegroundFn = HWND(WINAPI*)();
using KeyStateFn = SHORT(WINAPI*)(int);

struct Slot {
    void** address{};
    void* original{};  // what it held: the function, or the hook of a mod that came first
    void* hook{};
    void* function{};
};

ForegroundFn g_original{};
KeyStateFn g_key_state{};
std::atomic<HWND> g_menu{};
std::atomic<long> g_in_flight{};
std::vector<Slot> g_slots;

HWND WINAPI foreground_hook() {
    g_in_flight.fetch_add(1, std::memory_order_acq_rel);
    HWND foreground = g_original();
    if (foreground && foreground == g_menu.load(std::memory_order_acquire)) foreground = nullptr;
    g_in_flight.fetch_sub(1, std::memory_order_acq_rel);
    return foreground;
}

SHORT WINAPI key_state_hook(int key) {
    g_in_flight.fetch_add(1, std::memory_order_acq_rel);
    const HWND menu = g_menu.load(std::memory_order_acquire);
    const SHORT state = menu && GetForegroundWindow() == menu ? SHORT{} : g_key_state(key);
    g_in_flight.fetch_sub(1, std::memory_order_acq_rel);
    return state;
}

bool write_slot(void** slot, void* value) {
    DWORD old{};
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old)) return false;
    InterlockedExchangePointer(slot, value);
    DWORD ignored{};
    VirtualProtect(slot, sizeof(void*), old, &ignored);
    return true;
}

// Every import slot of `module` for the function, whichever import descriptor (user32.dll, USER32.dll, ...) it
// belongs to. Another mod may have put its own hook there (ViceHook does), so the name counts too.
std::vector<void**> find_slots(HMODULE module, const char* name, void* function) {
    std::vector<void**> slots;
    const auto base = reinterpret_cast<std::uint8_t*>(module);
    const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return slots;
    const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return slots;
    const auto& directory = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!directory.VirtualAddress || !directory.Size) return slots;
    for (auto descriptor = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + directory.VirtualAddress);
         descriptor->Name; ++descriptor) {
        if (!descriptor->FirstThunk) continue;
        // The names are in a table of their own, in the same order.
        const auto* names = descriptor->OriginalFirstThunk ?
            reinterpret_cast<const IMAGE_THUNK_DATA64*>(base + descriptor->OriginalFirstThunk) : nullptr;
        for (auto thunk = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + descriptor->FirstThunk);
             thunk->u1.Function; ++thunk) {
            bool found = reinterpret_cast<void*>(thunk->u1.Function) == function;
            if (names && names->u1.AddressOfData) {
                if (!IMAGE_SNAP_BY_ORDINAL64(names->u1.Ordinal))
                    found = found || std::strcmp(name, reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(
                        base + names->u1.AddressOfData)->Name) == 0;
                ++names;
            }
            if (found) slots.push_back(reinterpret_cast<void**>(&thunk->u1.Function));
        }
    }
    return slots;
}

// `next` is what the hook calls: the function, or the hook that was there before.
template <typename Function>
std::string patch(HMODULE module, const char* name, void* function, Function hook, Function& next) {
    const auto slots = find_slots(module, name, function);
    next = reinterpret_cast<Function>(function);
    std::size_t shared{};
    for (void** slot : slots) {
        if (*slot == function) continue;
        next = reinterpret_cast<Function>(*slot);
        ++shared;
    }
    for (void** slot : slots) {
        void* const before = *slot;
        if (write_slot(slot, reinterpret_cast<void*>(hook)))
            g_slots.push_back({slot, before, reinterpret_cast<void*>(hook), function});
    }
    return std::to_string(g_slots.size()) + " import slot(s)" +
        (shared ? " (" + std::to_string(shared) + " shared with another mod)" : std::string{});
}

} // namespace

bool install(HWND menu_window) {
    if (!g_slots.empty()) return true;
    const HMODULE user32 = GetModuleHandleW(L"user32.dll");
    const auto foreground = user32 ? reinterpret_cast<void*>(GetProcAddress(user32, "GetForegroundWindow")) : nullptr;
    const auto key_state = user32 ? reinterpret_cast<void*>(GetProcAddress(user32, "GetAsyncKeyState")) : nullptr;
    const HMODULE host = GetModuleHandleW(nullptr);
    if (!foreground || !key_state || !host) return false;
    g_menu.store(menu_window, std::memory_order_release);
    struct Runner { const wchar_t* dll; const char* name; };
    HMODULE native{};
    const char* runner{};
    for (const Runner& known : {Runner{L"tequila_native.dll", "Tequila"}, Runner{L"darner_native.dll", "Darner"},
                                Runner{L"suspect_native.dll", "Suspect"}}) {
        if ((native = GetModuleHandleW(known.dll)) == nullptr) continue;
        runner = known.name;
        break;
    }
    if (native) {
        const auto patched = patch(native, "GetAsyncKeyState", key_state, &key_state_hook, g_key_state);
        gta6master_log::write("Host key filter: " + patched + " of " + runner + "'s native build patched.");
    } else {
        const auto patched = patch(host, "GetForegroundWindow", foreground, &foreground_hook, g_original);
        gta6master_log::write("Host foreground filter: " + patched + " patched.");
    }
    return !g_slots.empty();
}

bool uninstall() {
    if (g_slots.empty()) return true;
    bool restored = true;
    for (const Slot& slot : g_slots) {
        void* const now = *slot.address;
        // A mod that came first and left has put the function back; its own hook is gone.
        if (now == slot.function || now == slot.original) continue;
        // A mod that came later calls this hook and may put its address back: the DLL has to stay.
        restored = now == slot.hook && write_slot(slot.address, slot.original) && restored;
    }
    g_slots.clear();
    g_menu.store(nullptr, std::memory_order_release);
    if (!restored) {
        gta6master_log::write("Host input filter: an import slot could not be restored.");
        return false;
    }
    // A host thread may have read the slot just before it was restored.
    for (int i = 0; i < 100 && g_in_flight.load(std::memory_order_acquire) != 0; ++i) Sleep(10);
    Sleep(50);
    return g_in_flight.load(std::memory_order_acquire) == 0;
}

} // namespace host_input
