#pragma once
#include "nfsu/car_parts.h"
#include "nfsu/texture.h"
#include <string>

namespace nfsu {
// Display names such as HOOD RECT SMALL omit both the car prefix and
// the native part suffix. Resolve menu choices and trades by hash.
inline std::uint32_t garage_decal_layout(const std::string& car,unsigned zone,bool dense) {
    constexpr const char* names[]={"HOOD_RECT","FRONT_WINDOW_WIDE","REAR_WINDOW_WIDE",
        "LEFT_DOOR_RECT","RIGHT_DOOR_RECT","LEFT_QUARTER_RECT","RIGHT_QUARTER_RECT"};
    if(zone>=7)return 0;
    // SMALL describes an individual logo. Layout 2 fits eight on the
    // hood or two on a quarter panel. Other zones have one layout.
    return bin_hash(car+"_DECAL_"+names[zone]+(dense&&(zone==0||zone>=5)?"_SMALL":"_MEDIUM"));
}

// 4C7790/4C7A35 excludes CarTypeInfo 0, 1 and 5. Keep find_part()
// permissive for loading and transferring already equipped records.
inline bool garage_spoiler_fits(const std::string& car,const CarPartRecord& part) {
    return part.slot!=11||part.hash_0c!=bin_hash("NOHATCHBACK")||
           (car!="GOLF"&&car!="FOCUS"&&car!="PEUGOT");
}
}
