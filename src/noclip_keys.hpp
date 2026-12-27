#pragma once

#include <array>
#include <cstddef>

namespace noclip {

// The keys that take noclip up and down. Never Ctrl, Shift or Alt for this: hotkeys such as Ctrl+5
// are pressed with them, and at 100 m/s a moment of Ctrl took the character far below the street.
class VerticalKeys {
public:
    enum Key : std::size_t { Space, E, Q, Count };
    using Down = std::array<bool, Count>;

    // Noclip starts: a key that is already held (it can be the hotkey) waits for its release.
    void start(const Down& down) noexcept { waiting_ = down; }

    // Every frame, also while the keys do not count. 1 up, -1 down, 0 neither or both.
    [[nodiscard]] float read(const Down& down) noexcept {
        for (std::size_t i = 0; i < Count; ++i) waiting_[i] = waiting_[i] && down[i];
        const auto on = [&](Key key) { return down[key] && !waiting_[key]; };
        return (on(Space) || on(E) ? 1.0f : 0.0f) - (on(Q) ? 1.0f : 0.0f);
    }

private:
    Down waiting_{};
};

} // namespace noclip
