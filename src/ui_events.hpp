#pragma once

#include <cstdint>

// The events the game's own menus send to its scripts, as plain memory: no game dependency.
// The pause menu and the "mission failed" screen report the chosen item to the mission's script on
// a channel. The ids and the address of the sender are from Menyoo DX12
// (https://github.com/joeplenty/menyoo-dx12, MIT); the event's layout is what the game itself sends.
namespace ui_events {

constexpr std::uint32_t pause_channel = 0x01C46AD2;
constexpr std::uint32_t item_selected = 0xB841988C;
constexpr std::uint32_t skip_stage = 0xB0D1F534; // "Skip Checkpoint"

struct Event {
    std::uint32_t type{};
    std::uint32_t integer{};
    std::uint32_t item{};
    std::uint32_t chosen{}; // 1 in the game's own events
    std::uint32_t data[2]{};
};
static_assert(sizeof(Event) == 24);

constexpr Event selected(std::uint32_t item) { return {item_selected, 0, item, 1, {}}; }

// Whether a script listens to the channel. The manager keeps the listeners in a hash table: the
// number of groups at +0x38, the groups at +0x40, each with 16 control bytes (the top bit marks a
// free slot) and 16 slots. Reads game memory, so call it under fault_guard.
inline bool listened_to(const void* manager, std::uint32_t channel) {
    struct Slot { std::uint32_t channel, state, thread; };
    struct Group { std::uint8_t control[16]; Slot slots[16]; };
    static_assert(sizeof(Group) == 0xD0);
    const auto* bytes = static_cast<const std::uint8_t*>(manager);
    const auto groups = *reinterpret_cast<const std::uint32_t*>(bytes + 0x38);
    const auto* group = *reinterpret_cast<const Group* const*>(bytes + 0x40);
    if (!group || groups > 1024) return false;
    for (const auto* end = group + groups; group != end; ++group)
        for (int i = 0; i < 16; ++i)
            if (!(group->control[i] & 0x80) && group->slots[i].channel == channel && group->slots[i].thread)
                return true;
    return false;
}

} // namespace ui_events
