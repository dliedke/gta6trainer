#pragma once

// Skips the current part of a story mission: sends the mission's script the same event as the game's
// own "Skip Checkpoint" on the mission failed screen (see ui_events.hpp).
namespace mission_skip {

// Whether the running game has the expected code. Any thread.
[[nodiscard]] bool available() noexcept;
// Queues the skip; the outcome is in the menu status and the log. Any thread.
bool skip_stage();
// Game script thread, every frame (game_features::tick): logs what came of the last skip.
void tick() noexcept;

} // namespace mission_skip
