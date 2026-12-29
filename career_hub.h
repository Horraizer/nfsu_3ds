#pragma once

// Availability of a race and of a new profile are independent. Keep each
// visible label and its action together for both rendering and input.
struct CareerHub {
    enum class Action { Race, Customize, Rankings, Statistics, Save, Magazines, NewGamePlus, NoEvents };
    struct Entry { Action action; const char* label; };

    bool hasEvents, canStartPlus;
    constexpr unsigned size() const { return hasEvents && canStartPlus ? 7 : 6; }

    constexpr Entry entry(unsigned i) const {
        if (i == 0 && hasEvents) return {Action::Race, canStartPlus ? "Retry events" : "Go Race"};
        if (canStartPlus && i == (hasEvents ? 6u : 0u)) return {Action::NewGamePlus, "New Game+"};
        switch (i) {
        case 1: return {Action::Customize, "Customize"};
        case 2: return {Action::Rankings, "Rankings"};
        case 3: return {Action::Statistics, "Statistics"};
        case 4: return {Action::Save, "Save Game"};
        case 5: return {Action::Magazines, "Magazines"};
        default: return {Action::NoEvents, "No events"};
        }
    }

    constexpr unsigned move(unsigned i, bool across, int vertical) const {
        if (i >= size()) i = 0;
        if (across && (i ^ 1u) < size()) i ^= 1u;
        // The extra New Game+ row extends only the left column.
        const unsigned span = size() == 7 && !(i & 1u) ? 8 : 6;
        if (vertical < 0) return (i + span - 2) % span;
        if (vertical > 0) return (i + 2) % span;
        return i;
    }
};
