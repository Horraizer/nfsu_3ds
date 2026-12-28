#include "nfsu/race_run.h"
#include <algorithm>
namespace nfsu {
double RaceLiveClock::advance(std::uint64_t microseconds) {
    constexpr float period=1.F/display_hz;
    const float measured=std::clamp(float(double(microseconds)/1000000.)+remainder_,
                                    period,3.F*period);
    const int units=int(measured*3600.F+.5F);
    const int world_ticks=int(float(units)*(4000.F/3600.F)+.5F);
    remainder_=measured-float(world_ticks)*.00025F;
    return float(units)*(1.F/3600.F);
}
}
