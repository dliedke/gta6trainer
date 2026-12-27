#include "mission_skip.hpp"

#include "fault_guard.hpp"
#include "game_features.hpp"
#include "logger.hpp"
#include "native_invoker.hpp"
#include "ui_events.hpp"

#include <windows.h>

#include <cstdio>
#include <cstring>

namespace mission_skip {
namespace {

using i18n::Text;

constexpr std::uint32_t kSendEvent = 0x01B96760;   // bool(manager, channel, event)
constexpr std::uint32_t kEventManager = 0x074FC240; // pointer
constexpr std::uint32_t kMissionFlag = 0x09E40E38;  // byte, not 0 during a story mission
constexpr std::uint8_t kSendEventCode[]{0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53,
    0x48, 0x81, 0xEC, 0x78, 0x01, 0x00, 0x00, 0xC5, 0x78, 0x29, 0x84, 0x24, 0x60, 0x01, 0x00, 0x00};

// A second skip while the mission still loads the next part could leave it half loaded.
constexpr ULONGLONG kPause = 10000;
constexpr ULONGLONG kWatch = 20000;

// Game script thread only.
ULONGLONG g_sent_at{};
bool g_watching{};

bool mission_running() noexcept {
    return *reinterpret_cast<const volatile std::uint8_t*>(native_invoker::game_image_base() + kMissionFlag) != 0;
}

Text send() {
    if (!available()) return Text::SkipMissionUnavailable;
    if (!mission_running()) return Text::SkipMissionNone;
    const auto now = GetTickCount64();
    if (g_sent_at && now - g_sent_at < kPause) return Text::SkipMissionWait;
    const auto base = native_invoker::game_image_base();
    bool listening = false, sent = false;
    std::uint32_t code = 0;
    const auto event = ui_events::selected(ui_events::skip_stage);
    // Without an active script the game queues the event for the listener instead of running it at once.
    const native_invoker::OutsideScripts outside;
    const bool completed = fault_guard::guarded([&] {
        auto* const manager = *reinterpret_cast<void**>(base + kEventManager);
        listening = manager && ui_events::listened_to(manager, ui_events::pause_channel);
        if (listening)
            sent = reinterpret_cast<bool (*)(void*, std::uint32_t, const ui_events::Event*)>(base + kSendEvent)(
                manager, ui_events::pause_channel, &event);
    }, &code);
    char line[160];
    std::snprintf(line, sizeof(line), "Mission skip: listener %d, sent %d, fault 0x%08X.", listening, sent, code);
    gta6master_log::write(line);
    if (!completed) return Text::ActionFailed;
    if (!listening || !sent) return Text::SkipMissionUnavailable;
    g_sent_at = now;
    g_watching = true;
    return Text::SkipMissionSent;
}

} // namespace

bool available() noexcept {
    if (!native_invoker::ready()) return false;
    const auto base = native_invoker::game_image_base();
    return base && std::memcmp(reinterpret_cast<const void*>(base + kSendEvent), kSendEventCode,
        sizeof(kSendEventCode)) == 0;
}

bool skip_stage() {
    return game_features::queue_action(Text::ActionQueued, send);
}

void tick() noexcept {
    if (!g_watching) return;
    const auto elapsed = GetTickCount64() - g_sent_at;
    const bool running = mission_running();
    if (running && elapsed < kWatch) return;
    g_watching = false;
    char line[128];
    std::snprintf(line, sizeof(line), "Mission skip: %s %.1f s after the event.",
        running ? "a mission is still running" : "the mission ended", elapsed / 1000.0);
    gta6master_log::write(line);
}

} // namespace mission_skip
