#include "controls/boot_button.hpp"

#include <cassert>
#include <limits>

int main()
{
    using enum BootAction;
    BootButton button(false, 0, 30, 1000);

    // A bounce at each edge is ignored and the short press advances on release.
    assert(button.update(true, 10) == none);
    assert(button.update(false, 20) == none);
    assert(button.update(true, 30) == none);
    assert(button.update(true, 60) == none);
    assert(button.update(false, 300) == none);
    assert(button.update(true, 310) == none);
    assert(button.update(false, 320) == none);
    assert(button.update(false, 350) == next_phrase);

    // A hold fires once. Its release neither advances nor renders again.
    assert(button.update(true, 400) == none);
    assert(button.update(true, 430) == none);
    assert(button.update(true, 1399) == none);
    assert(button.update(true, 1400) == render);
    assert(button.update(true, 1800) == none);
    assert(button.update(false, 1900) == none);
    assert(button.update(false, 1930) == none);

    // Release sampled at the threshold still counts as a hold.
    assert(button.update(true, 2000) == none);
    assert(button.update(true, 2030) == none);
    assert(button.update(false, 3000) == none);
    assert(button.update(false, 3030) == render);

    BootButton held_at_startup(true, 0, 30, 1000);
    assert(held_at_startup.update(true, 1100) == none);
    assert(held_at_startup.update(false, 1200) == none);
    assert(held_at_startup.update(false, 1230) == none);

    constexpr auto tick_max = std::numeric_limits<std::uint32_t>::max();
    BootButton wrapping(false, tick_max - 100, 30, 1000);
    assert(wrapping.update(true, tick_max - 50) == none);
    assert(wrapping.update(true, tick_max - 20) == none);
    assert(wrapping.update(true, 949) == render);
}
