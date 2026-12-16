#include "../src/logic.hpp"
#include <cassert>
#include <cstdio>
#include <string>

int main() {
    using namespace logic;

    Clicker c;
    std::string out;
    for (int i = 0; i < 10; i++) out += c.step(2, 3) ? '1' : '0';
    assert(out == "1100011000");

    std::vector<Box> boxes { { 0, 30, 100, 130 }, { 0, 30, 190, 220 } };
    auto gap = findGap(boxes, 0, 30, 150);
    assert(gap && gap->lo == 130 && gap->hi == 190);
    assert(!findGap(boxes, 100, 130, 150));                  // nothing in view
    assert(!findGap({ { 0, 30, 600, 630 } }, 0, 30, 150));   // too wide to be a gap

    assert(ufoShouldClick(100, 150, -1, 10, false, false));  // low and falling: jump
    assert(ufoShouldClick(165, 150, 1, 10, true, false));    // high on orb: slam
    assert(!ufoShouldClick(100, 150, -1, 10, true, false));  // never slam when low
    assert(!ufoShouldClick(150, 150, 0, 10, false, false));
    assert(ufoShouldClick(200, 150, 1, 10, false, true));    // mirrored when upside down

    assert(waveShouldHold(100, 150, 0, 3, false));
    assert(!waveShouldHold(100, 150, 0, 3, true));

    // wave following a corridor (half height 30) that moves up and down
    float y = 150, last = 150, worst = 0, previousCenter = 150;
    for (int t = 0; t < 2400; t++) {
        float center = 150 + 40 * std::sin(t / 150.f);
        float dy = y - last;
        last = y;
        float drift = std::clamp(center - previousCenter, -3.f, 3.f);
        previousCenter = center;
        y += waveShouldHold(y, center + drift * 3, dy, 3, false) ? 1.3f : -1.3f;
        if (t > 100) worst = std::max(worst, std::abs(y - center));
    }
    std::printf("moving-gap worst offset: %.1f units\n", worst);
    assert(worst < 15);
    std::puts("all logic tests passed");
}
