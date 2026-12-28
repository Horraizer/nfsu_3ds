#pragma once
#include "nfsu/race_timing.h"
#include "nfsu/race_standings.h"

namespace nfsu {
// Private entry point for the world session. The donor timing API and
// data structures are still used by the previously built objects.
bool step_ordered_race_timing(const RaceRoute& route, const RaceTimingConfig& config,
                      RaceTimingState& state, const RaceTimingInput* inputs,
                      std::vector<RaceTimingEvent>& events, std::string& error,
                      const unsigned* knockout_order,const RaceStandings* previous_standings);
}
