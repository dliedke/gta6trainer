#include "noclip_keys.hpp"

#include <cstdio>

#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            std::fprintf(stderr, "line %d: %s\n", __LINE__, #condition); \
            return 1; \
        } \
    } while (false)

namespace {

using noclip::VerticalKeys;
constexpr VerticalKeys::Down kNone{};
constexpr VerticalKeys::Down kSpace{true, false, false};
constexpr VerticalKeys::Down kE{false, true, false};
constexpr VerticalKeys::Down kQ{false, false, true};
constexpr VerticalKeys::Down kSpaceQ{true, false, true};

int run() {
    VerticalKeys keys;
    CHECK(keys.read(kSpace) == 1.0f && keys.read(kE) == 1.0f && keys.read(kQ) == -1.0f);
    CHECK(keys.read(kNone) == 0.0f && keys.read(kSpaceQ) == 0.0f);  // both together stand still

    // Switched on with Q as the hotkey: it does not count until its release, another key does at once.
    keys.start(kQ);
    CHECK(keys.read(kQ) == 0.0f && keys.read(kSpaceQ) == 1.0f && keys.read(kQ) == 0.0f);
    CHECK(keys.read(kNone) == 0.0f && keys.read(kQ) == -1.0f);

    keys.start(kSpace);
    CHECK(keys.read(kSpace) == 0.0f && keys.read(kNone) == 0.0f && keys.read(kSpace) == 1.0f);
    return 0;
}

} // namespace

int main() {
    const int result = run();
    if (!result) std::puts("noclip keys: ok");
    return result;
}
