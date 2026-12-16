// Pure maths with no game types, so it can be tested on any computer.
#pragma once
#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

namespace logic {

struct Box { float minX, maxX, minY, maxY; };
struct Gap { float lo, hi; };

// Finds the open vertical space around `y` inside the column [x0, x1].
// Returns nothing if there are no obstacles, or the space is too wide to count as a gap.
inline std::optional<Gap> findGap(
    std::vector<Box> const& boxes, float x0, float x1, float y,
    float floorY = 90.f, float defaultSpan = 120.f, float maxGap = 210.f
) {
    std::vector<Gap> used;
    for (auto const& b : boxes) {
        if (b.maxX >= x0 && b.minX <= x1) used.push_back({ b.minY, b.maxY });
    }
    if (used.empty()) return std::nullopt;

    std::sort(used.begin(), used.end(), [](Gap a, Gap b) { return a.lo < b.lo; });
    std::vector<Gap> merged;
    for (auto const& g : used) {
        if (!merged.empty() && g.lo <= merged.back().hi)
            merged.back().hi = std::max(merged.back().hi, g.hi);
        else merged.push_back(g);
    }

    // the free spaces between the occupied ranges
    constexpr float open = 1e9f;
    std::optional<Gap> best;
    float bestDistance = open;
    float previous = -open;
    for (size_t i = 0; i <= merged.size(); i++) {
        Gap space { previous, i < merged.size() ? merged[i].lo : open };
        if (i < merged.size()) previous = merged[i].hi;

        space.lo = std::max(space.lo, floorY);
        if (space.hi <= space.lo) continue;
        float distance = y < space.lo ? space.lo - y : (y > space.hi ? y - space.hi : 0.f);
        if (distance < bestDistance) {
            bestDistance = distance;
            best = space;
        }
    }
    if (!best) return std::nullopt;
    if (best->hi >= open) best->hi = best->lo + defaultSpan;
    if (best->hi - best->lo > maxGap) return std::nullopt;
    return best;
}

// Holds for `hold` physics steps, releases for `release`, repeats.
struct Clicker {
    int phase = 0;
    bool step(int hold, int release) {
        hold = std::max(hold, 1);
        release = std::max(release, 1);
        phase %= hold + release;
        return phase++ < hold;
    }
    void reset() { phase = 0; }
};

// How far the UFO may drift from the orb before it gets corrected.
// room = distance from the orb to the nearest spike, tightness = 10..100 percent.
inline float ufoBand(float room, float playerHalf, int tightness) {
    float spare = std::max(room - playerHalf, 0.f);
    float looseness = (110 - std::clamp(tightness, 10, 100)) / 100.f;
    return std::clamp(spare * looseness, 1.f, 40.f);
}

// Should the UFO bot click now? A click on the black orb slams it down,
// a click away from the orb makes the UFO jump up. All "up/down" is relative to gravity.
inline bool ufoShouldClick(float y, float targetY, float dy, float band, bool touchingOrb, bool upsideDown) {
    float sign = upsideDown ? -1.f : 1.f;
    float height = sign * (y - targetY);
    float speed = sign * dy;
    if (touchingOrb) return height > band && speed >= 0.f;
    return height < -band && speed <= 0.f;
}

// Should the wave be holding? Looks a few steps ahead so it doesn't overshoot.
inline bool waveShouldHold(float y, float targetY, float dy, int lead, bool upsideDown) {
    bool wantUp = y + std::clamp(dy, -10.f, 10.f) * lead < targetY;
    return wantUp != upsideDown;
}

}
