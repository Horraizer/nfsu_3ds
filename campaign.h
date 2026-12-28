#pragma once
#include "nfsu/career.h"
#include "nfsu/race_result.h"
#include "nfsu/career_garage.h"
#include <algorithm>
#include <string>
#include <utility>
#include <vector>
#include "fitment.h"
#include "finish33.h"
#include "lights33.h"
#include "league.h"
#include "settings33.h"
#include "garage46.h"
#include "profile44.h"
#include "marks46.h"
inline bool wheel33(const std::string&,std::uint32_t key){
 static const std::uint32_t all[]={
 #include "hubs33.inc"
 };
 return std::binary_search(std::begin(all),std::end(all),key);
}
// A trade can carry a valid part record with no visible mesh. Preserve
// the shared saved selection only for zero-instance records confirmed
// at every source LOD. Such parts still cannot be bought in this pack.
inline bool invisibleTransfer35(const std::string& name,std::uint32_t key){
 struct Item{const char* name;std::uint32_t part;};
 static const Item items[]={
 #include "absent35.inc"
 };
 for(const auto& r:items)if(r.part==key&&name==r.name)return true;
 return false;
}
inline bool bodyModel33(const std::string& name,unsigned slot,std::uint32_t part){
 if(!part||slot>15)return false;
 struct Entry{const char* name;unsigned slot;std::uint32_t part;};
 static const Entry table[]={
#include "body33.inc"
 };
 for(auto& r:table)if(slot==r.slot&&part==r.part&&name==r.name)return true;
 return false;
}

// All mutations are applied to a copy. Never publish a failed write.
struct Campaign {
 using Page=nfsu::CareerPage;
 using Profile=nfsu::CareerProfile;
 nfsu::CareerCatalog catalog;
 Profile profile;
 std::filesystem::path base;
 std::string error;
 std::vector<unsigned> available;
 bool packComplete=false,selectionDirty=false;
 bool flushSelection(){return !selectionDirty||commit(profile);}
 bool problem(const char* why){error=why;return false;}
 void attach(nfsu::CareerCatalog&& rules,Profile&& p,const std::filesystem::path& file){
  catalog=std::move(rules);base=file;publish(std::move(p));
 }
 void publish(Profile next){
  profile=std::move(next);
  careerTrace("state page=%u event=%u car=%s bank=%u difficulty=%u",unsigned(profile.page),
     unsigned(profile.selected_event),profile.car.c_str(),unsigned(profile.bank),unsigned(profile.difficulty));
  available=profile.page==Page::map||profile.page==Page::menu?catalog.available(profile):std::vector<unsigned>{};
  available.erase(std::remove_if(available.begin(),available.end(),[](unsigned id){return !id||!league::find(id);}),available.end());
  packComplete=profile.page==Page::menu&&available.empty();
 }
 bool canEnter(unsigned id)const{return std::find(available.begin(),available.end(),id)!=available.end();}
 bool commit(Profile next){
  error.clear();
#ifdef LAP_METER
  if(base.empty())return problem("Benchmark cannot save");
#endif
  if(catalog.free_drive()){
   if(!next.bonus_preset.empty()&&!next.using_m3())return problem("Prize car is read only");
   if(next.page!=Page::garage||!(next.using_m3()?local40::saveBody41(base,next.m3_body):local40::saveRide(base,catalog,next)))return problem("Cannot save Quick Race car");
  }else {
#if (defined(SHARED41) || defined(__3DS__)) && !defined(HUB_TEST40) && !defined(FLEET_TEST35) && !defined(PAINT_TEST33)
   if(!profiles44::active.save(base,catalog,next,error))return false;
#else
   // The standalone host generators and these three probes export a
   // different fixture to a fresh base without opening it in the frontend.
   if(!nfsu::save_career(base,catalog,next,error))return false;
#endif
  }
  publish(std::move(next));selectionDirty=false;return true;
 }
 bool intro(){
  auto next=profile;
  return catalog.intro_won(next,error)&&commit(std::move(next));
 }
 bool buy(unsigned index){
  auto next=profile;
  return catalog.buy(next,index,error)&&commit(std::move(next));
 }
 bool acknowledge(const std::string& name,bool confirmed){
  if(name.empty()||catalog.pending_movie(profile,confirmed)!=name)return problem("Wrong pending movie");
  auto next=profile;
  return catalog.movie_finished(next,error)&&commit(std::move(next));
 }
 bool move(bool prev){
  auto it=std::find(available.begin(),available.end(),profile.selected_event);
  if(it==available.end()||(prev?it==available.begin():it+1==available.end()))return true;
  auto next=profile;next.tournament={};next.selected_event=prev?it[-1]:it[1];
  publish(std::move(next));selectionDirty=true;return true;
 }
 bool begin(){
  if(profile.page!=Page::map||!canEnter(profile.selected_event))return problem("Event unavailable");
  auto next=profile;
  return catalog.begin_event(next,error)&&commit(std::move(next));
 }
 bool briefingBack(){
  if(profile.page!=Page::briefing)return problem("No briefing");
  if(profile.tournament.round){
   auto next=profile;return catalog.abandon_event(next,error)&&commit(std::move(next));
  }
  auto next=profile;next.movie_event=next.movie_phase=0;next.page=Page::map;
  return commit(std::move(next));
 }
 bool difficulty(bool prev){
  if(profile.tournament.round)return true;
  if(profile.page!=Page::briefing)return problem("No briefing");
  auto next=profile;next.difficulty=(next.difficulty+(prev?2:1))%3;
  publish(std::move(next));selectionDirty=true;return true;
 }
 bool menu(bool map){
  if(profile.page!=(map?Page::menu:Page::map))return problem("Wrong career page");
  auto next=profile;next.page=map?Page::map:Page::menu;
  if(map){
   if(packComplete)return true;
   if(!canEnter(next.selected_event))next.selected_event=available.front();
  }
  return commit(std::move(next));
 }
 bool customize(){
  auto next=profile;
  return catalog.enter_customization(next,error)&&commit(std::move(next));
 }
 bool leaveShop(){
  if(profile.page!=Page::garage)return problem("Not in garage");
  auto next=profile;next.page=Page::menu;return commit(std::move(next));
 }
 std::uint32_t paintColor(const std::string& car,std::uint32_t key,unsigned slot=30)const{
  if(key){
   const auto& tuning=catalog.tuning();
   auto part=tuning.find_part(car,slot,key);
   if(part){
    auto hash=[](const char* s){std::uint32_t h=~0u;while(*s)h=h*33+*s++;return h;};
    unsigned r=0,g=0,b=0,mask=0;
    for(int j=0;j<part->attribute_count;++j){
     auto& a=tuning.parts().attributes.at(part->attribute_index+j);
     if(a.key==hash("RED")){r=a.value&255;mask|=1;}
     if(a.key==hash("GREEN")){g=a.value&255;mask|=2;}
     if(a.key==hash("BLUE")){b=a.value&255;mask|=4;}
    }
    if(mask==7)return 0xff000000u|(b<<16)|(g<<8)|r;
   }
  }
  return 0;
 }
 bool missingFinish(const Profile& next)const{
  if(next.using_m3()||next.car!=profile.car)return false;
  const auto& slots=next.ride.installed;
  for(unsigned i:{37u,38u,40u})if(slots[i]&&slots[i]!=profile.ride.installed[i]){
   if((i==38&&invisibleTransfer35(next.car,slots[11]))||
      !garage46::paintable(i,next.ride.performance[2],slots[11],slots[15]))return true;
  }
  return false;
 }
 bool supported(const Profile& next)const{
  if(missingFinish(next))return false;
  if(next.using_m3())return catalog.can_customize_m3(next)&&nfsu::valid_m3_body(next.m3_body);
  const bool trading=next.car!=profile.car;
  if(trading&&std::none_of(catalog.cars().begin(),catalog.cars().end(),
      [&](const auto& c){return c.name==next.car;}))return false;
  for(unsigned i=1;i<next.ride.installed.size();++i){
   if(i>=19&&i<=25)continue;
   auto key=next.ride.installed[i];
   unsigned panel=i>=59&&i<=114?19+(i-59)/8:0;
   if(!key||(!trading&&key==profile.ride.installed[i]&&(!panel||next.ride.installed[panel]==profile.ride.installed[panel])))continue;
   if(panel){
    if(!marks46::supported(next.car,i,next.ride.installed[panel],key,key==profile.ride.installed[i]))return false;
    continue;
   }
   if(i==17&&wheel33(next.car,key))continue;
   if(bodyModel33(next.car,i,key))continue;
   if(i==11&&invisibleTransfer35(next.car,key)){
    if(!trading)return false;
    continue;
   }
   if((i==115||i==116)&&light33::lookup(i,key))continue;
   if(i==30&&paintColor(next.car,key))continue;
   if(i>=31&&i<=34&&films33::find(next.car,key))continue;
   if(i>=37&&i<=41&&paintColor(next.car,key,i))continue;
   if(i>=42&&i<=57&&paintColor(next.car,key,i))continue;
   if(!hasModel(next.car,i,key,0))return false;
  }
  return true;
 }
 bool install(nfsu::CareerGarage& browser,std::string& message){
  auto next=profile;
  bool purchase=false;
  auto staged=browser;
  if(!staged.accept(catalog,next,purchase,message))return true;
  if(purchase){
   if(!supported(next)){
    message=missingFinish(next)?"No paint surface - no charge":"Not in this pack - no charge";
    return true;
   }
   if(!commit(std::move(next)))return false;
   message="Installed";
  }
  browser=std::move(staged);return true;
 }
 int styleMultiplier()const{
  nfsu::InstalledPartSelection selection{};
  // The NG+ car remains parked in profile.ride. Score the same preset
  // used by resolve_career_ride, including after a save and return.
  if(profile.using_m3()){
   if(const auto* bonus=catalog.bonus_car(nfsu::kM3Preset))selection=bonus->parts;
  }else for(unsigned i=0;i<profile.ride.installed.size();++i)
   if(profile.ride.installed[i])if(auto* part=catalog.tuning().find_part(profile.car,i,profile.ride.installed[i]))selection.records[i]=part->index;
  return nfsu::post_race_style_multiplier(catalog.tuning().reputation(selection));
 }
 // One publish point. The statistics and the outcome must reach the same slot.
 bool recordResult(const nfsu::CareerRaceReport& r,unsigned place,
                   const std::array<unsigned,4>& order,bool retry,bool resetSeries=false){
  if(profile.page==Page::intro)return true;
  if(profile.page!=Page::briefing||!profile.selected_event||profile.movie_phase||
     !league::find(profile.selected_event,profile.tournament.round))return problem("Race not started");
  auto next=profile;
  nfsu::record_career_statistics(next.statistics,catalog.statistics_track_mask(profile.selected_event,profile.tournament.round),r);
  next.magazine_pending|=r.magazine_records;
  if(retry){
   ++next.restarts;
   if(resetSeries){
    if(!next.tournament.event)return problem("Not a series");
    next.tournament.round=0;next.tournament.places={};
   }
  }else{
   if(!nfsu::apply_career_race_result(catalog,next,place,order,int(r.style),error,r.finished_normally))return false;
  }
  return commit(std::move(next));
 }
 bool restart(){
  if(profile.page==Page::intro)return true;
  auto next=profile;++next.restarts;return commit(std::move(next));
 }
 bool finish(unsigned place,int style,bool normal,const std::array<unsigned,4>& places={}){
  if(profile.page!=Page::briefing||!profile.selected_event||!league::find(profile.selected_event,profile.tournament.round)||profile.movie_phase)return problem("Race not started");
  auto next=profile;
  return nfsu::apply_career_race_result(catalog,next,place,places,style,error,normal)&&commit(std::move(next));
 }
};
