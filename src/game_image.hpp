#pragma once

#include <windows.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>

// How to recognize the supported game build (Scarlett 1.0.2.1) in memory. The runner maps the image
// into its own process, so it is not always in the module list. The native modes of Tequila and Darner and
// Suspect Native run a Windows build of the same image instead, made on the player's PC: every section of the
// game is at its address, and the runner's own sections come after them. Only this tells the two apart. The
// header hides it in memory, because mods know the build by it: Darner writes the original's SizeOfImage
// there, and Suspect the original's number of sections too. What the system needs stays: the entry point and
// the imports are in the runner's sections.
namespace game_image {

inline constexpr DWORD timestamp = 0x6AF783D4;
inline constexpr DWORD size = 0x0B06D000;
inline constexpr DWORD native_build_adds = 0x01000000;  // At most; it was 0x6000 in Tequila 0.7, Darner 2026.12.24 and Suspect 3.2.2.

inline bool is_native_build(DWORD image_size) noexcept { return image_size > size; }

// Where the last thing the header knows of ends, in whole pages: a section, the entry point or a data directory.
// What lies further out than a runner's sections can be makes no sense and does not count.
inline DWORD contents_end(const std::uint8_t (&page)[0x1000], const IMAGE_NT_HEADERS64& nt,
                          std::size_t nt_offset) noexcept {
    ULONGLONG end = 0;
    const auto reach = [&end](ULONGLONG address, ULONGLONG bytes) {
        const ULONGLONG last = (address + bytes + 0xFFF) & ~ULONGLONG{0xFFF};
        if (last <= ULONGLONG{size} + native_build_adds) end = (std::max)(end, last);
    };
    reach(nt.OptionalHeader.AddressOfEntryPoint, 1);
    const std::size_t directories = (std::min<std::size_t>)(nt.OptionalHeader.NumberOfRvaAndSizes,
        IMAGE_NUMBEROF_DIRECTORY_ENTRIES);
    for (std::size_t index = 0; index < directories; ++index) {
        if (index == IMAGE_DIRECTORY_ENTRY_SECURITY) continue;  // a place in the file, not in memory
        reach(nt.OptionalHeader.DataDirectory[index].VirtualAddress, nt.OptionalHeader.DataDirectory[index].Size);
    }
    const std::size_t table = nt_offset + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + nt.FileHeader.SizeOfOptionalHeader;
    const std::size_t count = nt.FileHeader.NumberOfSections;
    if (table > sizeof(page) || count > (sizeof(page) - table) / sizeof(IMAGE_SECTION_HEADER))
        return static_cast<DWORD>(end);
    for (std::size_t index = 0; index < count; ++index) {
        IMAGE_SECTION_HEADER section{};
        std::memcpy(&section, page + table + index * sizeof(section), sizeof(section));
        reach(section.VirtualAddress, section.Misc.VirtualSize);
    }
    return static_cast<DWORD>(end);
}

// `page` holds the first page of a memory allocation. Returns the size of the game's image with all of its
// sections, 0 when it is not the game.
inline DWORD size_in_header(const std::uint8_t (&page)[0x1000]) noexcept {
    IMAGE_DOS_HEADER dos{};
    std::memcpy(&dos, page, sizeof(dos));
    if (dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < 0 ||
        static_cast<std::size_t>(dos.e_lfanew) > sizeof(page) - sizeof(IMAGE_NT_HEADERS64)) return 0;
    IMAGE_NT_HEADERS64 nt{};
    std::memcpy(&nt, page + dos.e_lfanew, sizeof(nt));
    const DWORD image_size = nt.OptionalHeader.SizeOfImage;
    if (nt.Signature != IMAGE_NT_SIGNATURE || nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
        nt.FileHeader.TimeDateStamp != timestamp || image_size < size || image_size - size > native_build_adds) return 0;
    return (std::max)(image_size, contents_end(page, nt, static_cast<std::size_t>(dos.e_lfanew)));
}

// The same for the image at `base`, 0 when nothing can be read there. The header is copied by the system,
// also from the own process: another thread can free the memory at any time, and reading it directly
// then crashed the game.
inline DWORD size_at(HANDLE process, const void* base) noexcept {
    std::uint8_t page[0x1000];
    SIZE_T read{};
    return ReadProcessMemory(process, base, page, sizeof(page), &read) && read == sizeof(page)
        ? size_in_header(page) : 0;
}

// Whether the process has the game mapped. Takes up to a second in a running game, so not for a UI
// thread. The handle needs PROCESS_QUERY_INFORMATION and PROCESS_VM_READ.
inline bool mapped_in(HANDLE process) noexcept {
    std::uintptr_t address = 0;
    MEMORY_BASIC_INFORMATION region{};
    while (VirtualQueryEx(process, reinterpret_cast<const void*>(address), &region, sizeof(region))) {
        if (region.State == MEM_COMMIT && region.BaseAddress == region.AllocationBase &&
            !(region.Protect & (PAGE_NOACCESS | PAGE_GUARD)) && size_at(process, region.BaseAddress)) return true;
        const auto next = reinterpret_cast<std::uintptr_t>(region.BaseAddress) + region.RegionSize;
        if (next <= address) break;
        address = next;
    }
    return false;
}

} // namespace game_image
