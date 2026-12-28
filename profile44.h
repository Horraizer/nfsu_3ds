#pragma once
#include "nfsu/career_profiles.h"
#include "bridge46/career_session.h"
#include <algorithm>
#include <vector>
// A profile and its name can survive a failure to write the active slot.
// Offer retry by ID only for a profile newly made by this call.
namespace profiles44 {
using Entry=nfsu::CareerProfileEntry;
// Shared with the single live Campaign. Picker and statistics probes
// always use the read-only load_career API and cannot move this cursor.
inline nfsu::CareerSaveSession active;
template<class Action> bool create(nfsu::CareerProfiles& saves,const std::string& name,
 Entry& entry,std::string& error,Action action){
 entry={};
 std::vector<Entry> prior;unsigned selected=0;
 if(!saves.list(prior,selected,error))return false;
 if(action())return true;
 if(entry.id){error="Profile saved. Press A to select it.";return false;}
 entry={};
 std::vector<Entry> current;std::string lookup;
 if(saves.list(current,selected,lookup))for(const auto& row:current){
  if(row.id&&row.name==name&&std::none_of(prior.begin(),prior.end(),[&](const auto& old){return old.id==row.id;})){
   entry=row;error="Profile saved. Press A to select it.";break;
  }
 }
 return false;
}
inline bool retry(nfsu::CareerProfiles& saves,const Entry& row,const nfsu::CareerCatalog& catalog,
 nfsu::CareerProfile& next,std::string& error){
 if(!row.id||!nfsu::load_career(row.base,catalog,next,error)||!saves.select(row.id,error))return false;
 next.name=row.name;
 return true;
}
}
