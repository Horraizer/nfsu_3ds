#pragma once
#include "settings33.h"
#include "league.h"

// A quick race borrows a real grid including traffic, AI, route, direction
// and laps. Tournament legs are single races here, never career results.
struct Quick40 {
 using Mode=nfsu::RaceType;
 struct Route{unsigned event,round,track;bool reverse;std::string name;};
 struct Group{Mode id;const char* title;std::vector<Route> courses;};
 std::vector<Group> groups;
 unsigned mode=0,course=0,car=0,level=1;
 std::vector<std::string> choices;
 std::uint32_t earned=0;
 unsigned total(const nfsu::CareerCatalog&)const{return unsigned(choices.size());}
 const nfsu::CareerBonusCar* reward(const nfsu::CareerCatalog& db)const{
  return car<choices.size()?db.bonus_car(choices[car]):nullptr;
 }
 bool bmw(const nfsu::CareerCatalog& db)const{
  auto* b=reward(db);return b&&b->preset==nfsu::kM3Preset;
 }
 bool lockedBuild(const nfsu::CareerCatalog& db)const{return reward(db)&&!bmw(db);}
 bool init(const nfsu::CareerCatalog& db,std::uint32_t points=0){
  std::string prior=car<choices.size()?choices[car]:std::string{};
  earned=points;choices=db.quick_cars(earned);
  if(choices.empty())return false;
  auto selected=std::find(choices.begin(),choices.end(),prior);
  car=selected==choices.end()?0u:unsigned(selected-choices.begin());
  static const std::pair<Mode,const char*> types[]={
   {Mode::circuit,"Circuit"},{Mode::sprint,"Sprint"},{Mode::drag,"Drag"},
   {Mode::drift,"Drift"},{Mode::lap_knockout,"Lap Knockout"},{Mode::time_trial,"Time Trial"}};
  groups.clear();
  for(auto [type,title]:types){
   Group group{type,title,{}};
   for(const auto& s:league::slots){
    nfsu::SupportedRaceSelection spec;
    if(!s.event||!nfsu::supported_race_selection(s.event,s.round,spec)||spec.type!=type)continue;
    auto& routes=group.courses;
    if(std::any_of(routes.begin(),routes.end(),[&](const auto& r){return r.track==s.track&&r.reverse==bool(s.direction);}))continue;
    const auto& names=db.free_courses();
    auto label=std::find_if(names.begin(),names.end(),[&](const auto& c){return unsigned(c.track)==s.track;});
    if(label==names.end())return false;
    routes.push_back({s.event,s.round,s.track,bool(s.direction),label->name});
   }
   if(!group.courses.empty())groups.push_back(std::move(group));
  }
  if(groups.empty()||db.starters().empty())return false;
  mode%=groups.size();course%=groups[mode].courses.size();car%=total(db);
  return true;
 }
 const Route& route()const{return groups.at(mode).courses.at(course);}
 void move(unsigned row,bool back,unsigned cars){
  auto step=[&](unsigned& val,unsigned n){val=(val+(back?n-1:1))%n;};
  if(row==0){step(mode,groups.size());course=0;}
  if(row==1)step(course,groups[mode].courses.size());
  if(row==2)step(car,cars);
  if(row==3)step(level,3);
 }
 bool setup(const nfsu::CareerCatalog& db,nfsu::CareerProfile& p,
            std::filesystem::path& file,bool shop,std::string& error)const{
  if(car>=choices.size()){error="Choose a Quick Race car";return false;}
  if(lockedBuild(db)){
   if(shop){error="Prize cars use their original setup";return false;}
   auto* b=reward(db);
   if(!db.quick_profile(b->preset,earned,p,error))return false;
   const auto& records=db.tuning().parts().records;
   for(unsigned i=0;i<p.ride.installed.size();++i){
    auto id=b->parts.records[i];
    if(!id||*id==nfsu::kNoCarPart)continue;
    if(*id>=records.size()){error="Incomplete prize car";return false;}
    const auto& part=records[*id];
    // A stock rim lives on the base model. Only extra rims use the accessory bank.
    if(i==17&&!part.upgrade_level)continue;
    p.ride.installed[i]=part.part_name_hash;
   }
   // No garage or save destination is attached to a showroom preset.
   file.clear();
  }else if(bmw(db)){
   if(!db.quick_profile(nfsu::kM3Preset,0,p,error))return false;
   file+="-qr41-M3GTR";
   local40::Body41 record;bool present=false;
   if(local40::read(file.string(),record,local40::Accept{},&present,&local40::quickRevision))
    p.m3_body=nfsu::M3Body(record.body);
   else if(present){error="Quick Race BMW data unavailable";return false;}
  }else{
   const auto& name=db.starters().at(car).name;
   if(!db.free_profile(name,p,error))return false;
   file+=std::string("-qr40-")+name;
   if(!local40::loadRide(file,db,p)){error="Quick Race ride data unavailable";return false;}
  }
  if(shop){p.page=nfsu::CareerPage::garage;return true;}
  p.page=nfsu::CareerPage::briefing;p.difficulty=level;
  p.selected_event=route().event;p.tournament.round=route().round;
  return true;
 }
};
