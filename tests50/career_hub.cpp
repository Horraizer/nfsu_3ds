// Host-only UI test. No simulated race reports, profiles or edits to saves.
#include "../career_hub.h"
#include <string_view>

using Hub = CareerHub;
using Action = Hub::Action;

constexpr bool navigation(Hub hub) {
    // The two columns wrap independently. Every visible entry is reachable
    // from the first by navigating the menu with the direction pad.
    unsigned reached = 0;
    for (unsigned column = 0; column < 2; ++column) {
        unsigned i = hub.move(0, column != 0, 0);
        for (unsigned n = 0; n < hub.size(); ++n) {
            if (i >= hub.size() || hub.entry(i).label[0] == '\0') return false;
            reached |= 1u << i;
            unsigned across = hub.move(i, true, 0);
            if (across >= hub.size() || hub.move(across, true, 0) != i) return false;
            unsigned down = hub.move(i, false, 1);
            if (down >= hub.size() || hub.move(down, false, -1) != i) return false;
            i = down;
        }
    }
    return reached == (1u << hub.size()) - 1;
}

constexpr Hub raceOnly{true, false}, neither{false, false};
constexpr Hub plusOnly{false, true}, both{true, true};
static_assert(raceOnly.size() == 6 && raceOnly.entry(0).action == Action::Race);
static_assert(neither.size() == 6 && neither.entry(0).action == Action::NoEvents);
static_assert(plusOnly.size() == 6 && plusOnly.entry(0).action == Action::NewGamePlus);
static_assert(both.size() == 7 && both.entry(0).action == Action::Race);
static_assert(std::string_view(both.entry(0).label) == "Retry events");
static_assert(both.move(0, false, -1) == 6 && both.move(6, false, 1) == 0);
static_assert(both.entry(6).action == Action::NewGamePlus);
static_assert(std::string_view(both.entry(6).label) == "New Game+");
static_assert(both.entry(1).action == Action::Customize && both.entry(2).action == Action::Rankings);
static_assert(both.entry(3).action == Action::Statistics && both.entry(4).action == Action::Save);
static_assert(both.entry(5).action == Action::Magazines);
static_assert(plusOnly.move(6, false, 0) == 0 && raceOnly.entry(6).action == Action::NoEvents);
static_assert(navigation(raceOnly) && navigation(neither) && navigation(plusOnly) && navigation(both));

int main() {}
