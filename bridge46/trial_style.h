#pragma once
#include "nfsu/race_style.h"

namespace nfsu {
// The public RaceStyle::load symbol stays compatible with the 3DS donor.
bool load_session_style(RaceStyle& score,const std::filesystem::path& root,
                        std::string& error,bool drift,bool time_trial);
}
