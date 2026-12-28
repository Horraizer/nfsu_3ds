#pragma once
#include "world_pack.h"
#include "nfsu/intro_ai.h"
#include "nfsu/ai_powertrain.h"
namespace square {
struct Field {
    VehicleHull body;
    ChaseCameraTable camera{};
    std::vector<RaceRivalSetup> racers;
    std::vector<RaceTrafficSetup> traffic;
    std::array<int, 3> context{};
    unsigned position = 2, selector = 1, seed = 0x60000000U;
    int decision = 0;
    float weight = 0, cap = 1, spacing = 0, clearance = 0, countdown = 1, cinematic = 0, end = 0;
    unsigned rivals = 3, tail = 0, clockSeed = 0;
    int deadline = 0;
    bool timed = false;
    template <bool save> static bool header(FILE *f, unsigned &count, bool *extra = nullptr) {
        // DED1 has three opponents and no session clock header.
        unsigned tag = extra && *extra ? 0x32444544 : 0x31444544, abi = sizeof(ChaseCameraTable);
        if (!block<save>(f, &tag) || (tag != 0x31444544 && tag != 0x32444544))
            return false;
        if (extra)
            *extra = tag == 0x32444544;
        return block<save>(f, &abi) && abi == sizeof(ChaseCameraTable) && block<save>(f, &count) &&
               count <= kRaceTrafficCapacity;
    }
    template <bool save> bool io(FILE *f) {
        auto w = [&](auto &v) { return block<save>(f, &v); };
        auto hull = [&](VehicleHull &a) { return RaceWorldContactProbe::hull<save>(f, a); };
        auto str = [&](std::string &s) {
            unsigned n = s.size();
            if (!w(n) || n > 64)
                return false;
            if constexpr (!save)
                s.resize(n);
            return block<save>(f, s.data(), n);
        };
        unsigned count = traffic.size();
        if constexpr (save) {
            rivals = racers.size();
            if (!timed && rivals != 3)
                return false;
        }
        if (!header<save>(f, count, &timed) ||
            (timed && (!w(rivals) || rivals > 3 || !w(deadline) || !w(tail) || !w(clockSeed))) ||
            !hull(body) || !w(camera) || !w(context) || !w(position) || !w(selector) || !w(seed) ||
            !w(decision) || !w(weight) || !w(cap) || !w(spacing) || !w(clearance) || !w(countdown) ||
            !w(cinematic) || !w(end))
            return false;
        if constexpr (!save) {
            racers.resize(rivals);
            traffic.resize(count);
        }
        for (auto &a : racers)
            if (!w(a.spec) || !w(a.pose) || !hull(a.hull) || !str(a.name) || !str(a.car_type) ||
                !w(a.ai_mode) || !w(a.actor_id) || !w(a.start_road))
                return false;
        for (auto &a : traffic)
            if (!w(a.spec) || !hull(a.hull) || !str(a.name) || !w(a.car_type))
                return false;
        return true;
    }
};
} // namespace square
