// The skip event and the search for a listener, on a table laid out like the game's.
#include "ui_events.hpp"

#include <cstdio>
#include <cstring>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    if (ok) return;
    std::printf("FAILED: %s\n", what);
    ++failures;
}

struct Table {
    alignas(16) std::uint8_t groups[2 * 0xD0]{};
    alignas(8) std::uint8_t manager[0x48]{};

    Table() {
        for (int group = 0; group < 2; ++group) std::memset(groups + group * 0xD0, 0x80, 16);
        const std::uint32_t count = 2;
        const void* first = groups;
        std::memcpy(manager + 0x38, &count, sizeof(count));
        std::memcpy(manager + 0x40, &first, sizeof(first));
    }
    void put(int group, int slot, std::uint32_t channel, std::uint32_t thread, bool used = true) {
        const std::uint32_t values[]{channel, 1, thread};
        groups[group * 0xD0 + slot] = used ? static_cast<std::uint8_t>(channel & 0x7F) : 0x80;
        std::memcpy(groups + group * 0xD0 + 16 + slot * 12, values, sizeof(values));
    }
    bool listened() const { return ui_events::listened_to(manager, ui_events::pause_channel); }
};

} // namespace

int main() {
    const auto event = ui_events::selected(ui_events::skip_stage);
    const std::uint32_t expected[]{0xB841988C, 0, 0xB0D1F534, 1, 0, 0};
    check(std::memcmp(&event, expected, sizeof(expected)) == 0, "the event has the game's layout");

    Table table;
    check(!table.listened(), "an empty table has no listener");
    table.put(0, 3, 0x14B6FFAA, 6);
    check(!table.listened(), "another channel does not count");
    table.put(1, 15, ui_events::pause_channel, 6, false);
    check(!table.listened(), "a freed slot does not count");
    table.put(1, 15, ui_events::pause_channel, 0);
    check(!table.listened(), "a slot without a script does not count");
    table.put(1, 15, ui_events::pause_channel, 6);
    check(table.listened(), "the last slot is found");

    std::memset(table.manager + 0x40, 0, 8);
    check(!table.listened(), "a manager without a table has no listener");
    if (!failures) std::puts("mission skip: ok");
    return failures;
}
