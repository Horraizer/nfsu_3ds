 nfsu::CareerGarage parts;
#include "hub40.h"
 bool uniqueReward()const{return campaign.profile.page==Campaign::Page::unique_reward;}
 bool showParts()const{return uniqueReward()||campaign.profile.page==Campaign::Page::garage;}
 string notice;
 array<float,3> before{},after{};
 u32 previewRgb=0;
 array<u32,120> dress{};
 unsigned revision=0,lastFocus=~0u,lastStage=~0u,brakeLevel=0;
 string lastLookCar;
 bool m3View=false;
 unsigned m3body=0;
 void reflect(){
  const auto& p=campaign.profile;
  auto display=showParts()&&parts.trade_review()!=1?parts.preview(p):p;
  if(showParts()){
   campaign.catalog.performance_ratings(p,before);
   campaign.catalog.performance_ratings(display,after);
  }
  noSurface=campaign.missingFinish(display);
  supported=campaign.supported(display);
  if(!supported&&display.car!=p.car){display=p;after=before;}
  bool bmw=display.using_m3();
  if(auto* cover=snapshot()){
   display.car=cover->car;display.ride.installed=cover->installed;display.ride.performance=cover->performance;
   bmw=cover->ng_m3;display.m3_body=cover->m3_body;
  }
  unsigned body=bmw?campaign.catalog.effective_m3_body(display):0;
  if(bmw){display.ride.installed.fill(0);display.ride.performance.fill(3);}
  if(m3View!=bmw||m3body!=body){++revision;m3View=bmw;m3body=body;}
  // Use the selected package or saved cover, never a previous cache
  // occupant. BMW wheel positions are already part of its own spec.
  tunnel.rise=bmw?0.f:garage46::wheelRise(display.car,display.ride.performance[1]);
  const auto brakes=bmw?0u:display.ride.performance[8];
  const auto focus=showParts()?parts.focus_slot():0u;
  if(!revision||dress!=display.ride.installed||lastLookCar!=display.car||
     lastFocus!=focus||lastStage!=display.ride.performance[2]||brakeLevel!=brakes){
   ++revision;dress=display.ride.installed;lastLookCar=display.car;
   lastFocus=focus;lastStage=display.ride.performance[2];brakeLevel=brakes;
  }
  previewRgb=bmw?0:paintColor(display.car,display.ride.installed[30]);
  swatches.clear();
  if(showParts()&&parts.page()==nfsu::GaragePage::colors)
   for(auto& entry:parts.entries())swatches.push_back(paintColor(display.car,entry.part,parts.slot()));
 }
 bool supported=true,cancelChoice=false,noSurface=false;
 vector<u32> swatches;
 static u32 paintColor(const string& car,u32 key,unsigned slot=30){
  return campaign.paintColor(car,key,slot);
 }
 bool modify(u32 k,bool prev,bool next){
  using P=nfsu::GaragePage;
  auto& c=campaign.catalog;auto& p=campaign.profile;
  if(!prev&&!next&&!(k&(KEY_A|KEY_B|KEY_DUP|KEY_DDOWN|KEY_X|KEY_ZL|KEY_ZR)))return true;
  if(!parts.confirming())cancelChoice=false;
  notice.clear();
  if(k&KEY_B){
   if(parts.back(c,p)&&!uniqueReward()){
     if(c.free_drive()){exitCode=9;return false;}
     hubRow=0;return store(campaign.leaveShop());}
  }else if(k&KEY_A){
   if(cancelChoice&&parts.confirming()){parts.back(c,p);cancelChoice=false;}
   else if(!supported&&parts.confirming()){parts.back(c,p);notice=noSurface?"No paint surface - no charge":"Not in this pack - no charge";}
   else if(!store(campaign.install(parts,notice)))return false;
  }else if(parts.confirming()||parts.dialog()!=nfsu::GarageDialog::none||parts.trade_review()){
   if(prev!=next||k&(KEY_DUP|KEY_DDOWN)){
    if(parts.confirming()&&!parts.trade_review()&&parts.page()!=P::performance_brands)cancelChoice=next||bool(k&KEY_DDOWN);
    else parts.move(prev||(k&KEY_DUP)?-1:1);
   }
  }else if(parts.page()==P::colors){
   if(k&KEY_X)parts.change_finish(1,c,p);
   else parts.move_color(int(next)-int(prev),bool(k&KEY_DDOWN)-bool(k&KEY_DUP));
  }else if(parts.page()==P::vinyl_layers&&(k&(KEY_ZL|KEY_ZR))){
   auto staged=parts;auto nextProfile=p;
   if(staged.reorder_vinyl(k&KEY_ZL?-1:1,c,nextProfile)){
    if(!store(campaign.commit(std::move(nextProfile))))return false;
    parts=std::move(staged);
   }
  }else if(k&KEY_X){
   if(parts.page()==P::decals_brands)parts.toggle_decal_color(c,p);
   else if(parts.page()==P::vinyl_layers)parts.edit_vinyl_colors(c,p,notice);
  }else if(prev!=next||k&(KEY_DUP|KEY_DDOWN))parts.move(prev||(k&KEY_DUP)?-1:1);
  reflect();
  careerTrace("garage page=%d index=%u priceBalance=%u color=%08x %s",int(parts.page()),parts.selected(),unsigned(p.bank),unsigned(previewRgb),notice.c_str());
  return true;
 }
 nfsu::CareerMagazineMenu press;
 PressText pressText;
 bool magazines()const{return nfsu::career_magazine_page(campaign.profile.page);}
 const nfsu::CareerMagazine* snapshot()const{
  if(!magazines()||!press.viewing()||press.cover_index()>=campaign.profile.magazine_covers.size())return nullptr;
  return &campaign.profile.magazine_covers[press.cover_index()];
 }
 string newName;
 profiles44::Entry pendingProfile;
 #if defined(SCRIPT)
 nfsu::CareerProfiles saves{"sdmc:/3ds/UG28Flow"};
 #else
 nfsu::CareerProfiles saves{"sdmc:/3ds/UGCareer"};
 #endif
 bool manualChoice=false,manualGrid=false;
 bool isDriftCard()const{
  nfsu::SupportedRaceSelection event;
  return nfsu::supported_race_selection(selected(),campaign.profile.tournament.round,event)&&event.type==nfsu::RaceType::drift;
 }
 bool gcChoice=false;
 bool canSelectGearbox()const{
  nfsu::SupportedRaceSelection event;
  return nfsu::supported_race_selection(selected(),campaign.profile.tournament.round,event)&&event.type!=nfsu::RaceType::drag;
 }
 bool briefing()const{return campaign.profile.page==Campaign::Page::briefing;}
 bool careerMenu()const{return campaign.profile.page==Campaign::Page::menu;}
 bool movieConfirmed=false,movieAuto=false,startNow=false,buyPending=false,purchaseSpoken=false;
 int entered=-1;
 bool wasLeft=false,wasRight=false;
 bool hint(int group){
  auto bit=nfsu::career_hint_bit(group);
  if(!bit||(campaign.profile.frontend_hints&bit))return true;
  if(!speech.play(group)){careerTrace("voice unavailable %d",group);return true;}
  auto next=campaign.profile;next.frontend_hints|=bit;
  return store(campaign.commit(std::move(next)));
 }
 bool updateVoice(){
  speech.active();
  int current=screen==ready?int(campaign.profile.page):-1;
  if(current==entered)return true;
  entered=current;
  if(current<0){speech.stop();return true;}
  if(magazines()){
   press.reset(campaign.profile);
   if(!pressText.load("romfs:/Languages/English.bin"))careerTrace("press text incomplete");
  }
  if(showParts()){if(uniqueReward())parts.reset_unique(campaign.catalog,campaign.profile);else parts.reset(campaign.catalog,campaign.profile);notice.clear();reflect();return true;}
  reflect();
  if(choosing())return hint(65);
  if(onMap())return hint(72);
  if(briefing()&&!campaign.catalog.free_drive()&&!campaign.profile.tournament.round){
   auto line=campaign.catalog.media(selected())->speech;
   if(line>=0&&!speech.play(line))careerTrace("briefing voice unavailable");
  }
  return true;
 }
 int exitCode=0;
 bool failed(const string& msg){
  careerTrace("career error %s",msg.c_str());exitCode=5;return false;
 }
 bool load(){
  if(!campaign.catalog.free_drive()&&!EventCard::init())return failed("Map texture");
  // Validate all event identities in one sequential read. The full-size
  // map textures stay in their individual files until actually displayed.
  auto catalog=unique_ptr<FILE,int(*)(FILE*)>(fopen("romfs:/racecards.bin","rb"),fclose);
  if(!catalog)return failed("Missing event catalog");
  for(auto& slot:league::slots)if(slot.event&&!cards[&slot-league::slots].load(catalog.get(),slot.grid))
   return failed("Missing description for event "+to_string(slot.event));
  if(fgetc(catalog.get())!=EOF||ferror(catalog.get()))return failed("Invalid event catalog");
  if((onMap()||briefing())&&(!selected()||!league::find(selected(),campaign.profile.tournament.round)))return failed("Invalid event");
  if(campaign.catalog.free_drive()&&briefing()){startNow=true;return true;}
  if(campaign.profile.page==Campaign::Page::intro){
   startNow=true;
   return true;
  }
  return choosing()||onMap()||briefing()||careerMenu()||showParts()||magazines();
 }
 unsigned prize=0;
 nfsu::CareerTournament series{};
 bool standings=false,dropSeries=false;
 unsigned configToActor[4]{};
 array<unsigned,4> places{};
 bool roundResult(const nfsu::RaceSession& s,bool normal){
  auto& saved=campaign.profile.tournament;
  if(!saved.event)return true;
  if(saved.event!=raceNumber||saved.round!=roundNumber||saved.round>=saved.places.size())return false;
  if(s.is_drift()){
   unsigned rank=0,seen=0;
   for(auto& row:s.drift_competition().standings()){
    if(unsigned(row.actor)>=4||(seen&(1u<<row.actor)))return false;
    seen|=1u<<row.actor;configToActor[row.actor]=rank;places[row.actor]=++rank;
   }
   if(seen!=15)return false;
  }else{
  if(engine.grid.racers.size()!=3)return false;
  auto results=s.result_positions();
  unsigned mask=1;
  places[0]=results[0];configToActor[0]=0;
  for(unsigned i=0;i<3;i++){
   unsigned key=unsigned(engine.grid.racers[i].actor_id-99);
   if(key<1||key>3||(mask&(1<<key)))return false;
   mask|=1<<key;places[key]=results[i+1];configToActor[key]=i+1;
  }
  }
  auto sorted=places;sort(sorted.begin(),sorted.end());
  if(sorted!=array<unsigned,4>{1,2,3,4})return false;
  series=saved;series.places[series.round++]=places;
  prize=series.outcome(normal)==nfsu::TournamentRoundOutcome::won?campaign.catalog.media(raceNumber)->reward[campaign.profile.difficulty]:0;
  auto points=series.totals();
  careerTrace("tournament race=%u round=%u places=%u,%u,%u,%u totals=%u,%u,%u,%u prize=%u",raceNumber,series.round,places[0],places[1],places[2],places[3],points[0],points[1],points[2],points[3],prize);
  return true;
 }
 bool confirmLeave=false,confirmSeries=false;
 bool record(bool leave,bool retrying=false,bool resetSeries=false){
  if(!raceNumber||campaign.catalog.free_drive())return true;
  nfsu::CareerRaceReport r{};
  auto& session=*engine.session;
  const auto& driver=session.timing().racers[0];
  r.started=true;r.won=!leave&&session.player_won();
  r.finished_normally=driver.status==nfsu::RacerStatus::normal_completion;
  r.totalled=driver.status==nfsu::RacerStatus::totalled;
  r.metres=raceStats.player_metres();
  r.style=leave?0:nfsu::post_race_style_subtotal(session)*campaign.styleMultiplier();
  int score=0;
  if(session.is_drift())for(const auto& row:session.drift_competition().standings())if(!row.actor)score=int(row.score);
  if(!leave&&r.finished_normally){
   for(const auto& row:session.result_rows())if(!row.racer){
    r.magazine_records=campaign.catalog.record_magazine_mask(
         raceNumber,roundNumber,campaign.profile.difficulty,row.best_lap_ticks,row.laps,score);break;
   }
  }
  const unsigned place=leave?0u:r.won?1u:std::max<unsigned>(session.player_position(),2u);
  if(!campaign.recordResult(r,place,places,retrying,resetSeries))return false;
  // Restart Tournament resets standings but keeps the live traffic slots.
  if(!campaign.profile.tournament.event)gridStream.leave();
  return true;
 }
 bool guideReady=false;
 void ensureGuide(){
  if(guideReady)return;
  eventPilot=nfsu::RaceRouteDriver(nfsu::race_event_driving_line(engine.event));
  if(engine.event>=2&&!engine.drag()&&!engine.drift())guide.build(routeView,engine.race.slot.direction,engine.event==2?3.f:0.f);
  dragPilot={};
  if(!engine.drag()&&!engine.drift())guide.passingLine(engine.race.slot.track,engine.race.slot.direction);
  if(engine.race.slot.track==1006&&!engine.race.slot.direction)guide.prepareLane(engine);
  guideReady=true;
 }
 bool startRace(bool assist,bool reset){
  if(!campaign.flushSelection())return failed(campaign.error);
  load26::Close releaseLoading;
  if(!load26::page.active()){
   if(!fenceGrid())return failed("Load fence");
   unsigned tip=0;
   const bool retrying=screen!=ready&&engine.session&&reset;
   if(retrying)tip=load26::tips.current();
   else if(campaign.profile.page==Campaign::Page::intro)tip=load26::tips.prologue();
   else if(const auto* e=nfsu::find_race_event(campaign.catalog.events(),campaign.profile.selected_event))
    tip=load26::tips.career(*e,campaign.profile);
   load26::page.open(retrying?"retry":"grid",tip);if(retrying)load26::page.run();
  }
  if(!engine.session||screen==ready){
   manualGrid=square::Drive::manualMode(manualChoice,briefing()&&!canSelectGearbox());
   if(!prepareGrid())return failed("Grid load: "+engine.error);
   reset=false;
  }
  load26::page.pulse();
  if(reset){
   if(raceNumber&&engine.difficulty!=campaign.profile.difficulty){
    engine.difficulty=campaign.profile.difficulty;
    if(!engine.configure(activeGrid,true))return failed(engine.error);
   }else if(engine.frame&&!engine.reset())return failed(engine.error);
   if(!engine.frame&&!engine.firstStep())return failed(engine.error);
   resetTrafficLod();
  }
  if(raceNumber&&(!briefing()||campaign.profile.selected_event!=raceNumber||campaign.profile.movie_phase||
       playerName!=(campaign.profile.using_m3()?nfsu::kM3Carrier:campaign.profile.car)||engine.m3!=campaign.profile.using_m3()||engine.difficulty!=campaign.profile.difficulty))return failed("Grid mismatch");
  motor.fx.lastSignal=0;
  while(engine.session->timing().stage==nfsu::RaceStage::none){
   if(engine.frame>7200||!engine.step(square::pad(0,false,false)))return failed("Race readiness");
  }
  careerTrace("ready frame=%u id=%u actors=%u",engine.frame,engine.opening.id,
     engine.opening.crowd?unsigned(engine.opening.crowd->actor_count()):0u);
  routeView.near=0;routeView.refresh(engine);guideReady=false;
  raceKeys.reset();irKeys.reset();shiftLatch=0;speed=0;lap=1;budget=0;mini={};hudData={};paused=false;raceStats={};
#if (defined(SCRIPT)&&!defined(PULSE))||defined(LAP_METER)
  assist=true;
#endif
  resourceChanged=true;load26::page.pulse();
  if(screen==ready)playlist40.choose(music.requested,true);
  automatic=assist;if(automatic)ensureGuide();screen=racing;finishPhase={};rows.clear();prize=0;
  series={};places={};standings=dropSeries=confirmLeave=confirmSeries=false;
  finishing=false;startNow=movieAuto=false;confirming=false;
  careerTrace("race start event=%u car=%s difficulty=%u contexts=%d,%d,%d laps=%d",raceNumber,playerName.c_str(),engine.difficulty,
    engine.grid.context[0],engine.grid.context[1],engine.grid.context[2],int(engine.race.slot.laps));
  return true;
 }
 bool retry(){
  if(!record(screen!=result,true))return failed(campaign.error);
  motor.mute();return startRace(automatic,true);
 }
 bool settle(){
  auto& race=*engine.session;
  const auto& driver=race.timing().racers[0];
  if(!nfsu::post_race_result_ready(driver))return failed("Race has no classified finish");
  const bool win=raceNumber?race.player_won():(driver.finish_valid&&driver.position==1);
  const auto place=win?1u:std::max<unsigned>(race.player_position(),2);
  careerTrace("race finish event=%u place=%u winner=%u ticks=%d lap=%d",raceNumber,place,unsigned(win),
    int(driver.finish_ticks),int(race.progress().lap));
  motor.mute();paused=finishing=false;budget=0;
  if(!raceNumber&&win){
   if(!driver.finish_valid||!campaign.intro())return failed(campaign.error);
   screen=ready;choice=0;finishPhase={};rows.clear();
   return true;
  }
  load26::Close releaseLoading;
  if(!fenceGrid())return failed("Result fence");
  load26::page.open("results",0);
  if(raceNumber&&win&&!campaign.catalog.free_drive())prize=campaign.catalog.media(raceNumber)->reward[campaign.profile.difficulty];
  if(!roundResult(race,driver.status==nfsu::RacerStatus::normal_completion))return failed("Invalid tournament results");
  rows=race.result_rows();
  if(!load26::finish()){exitCode=8;return false;}
  paused=false;resourceChanged=true;screen=result;
  return true;
 }
 unsigned selected()const{return campaign.profile.selected_event;}
 static const char* mode(unsigned number){
  nfsu::SupportedRaceSelection s;
  if(!nfsu::supported_race_selection(number,0,s))return "Event";
  switch(s.type){
   case nfsu::RaceType::circuit:return "Circuit";
   case nfsu::RaceType::sprint:return "Sprint";
   case nfsu::RaceType::drag:return "Drag";
   case nfsu::RaceType::drift:return "Drift";
   case nfsu::RaceType::time_trial:return "Time trial";
   case nfsu::RaceType::lap_knockout:return "Lap knockout";
  }
  return "Race";
 }
 bool race()const{return screen==racing;}
 void close(){
  if(EventCard::image.data){C3D_TexDelete(&EventCard::image);EventCard::image={};}
  speech.release();
 }
 bool store(bool ok){return ok||failed(campaign.error);}
 bool handle(u32 k,u32 held,int stick,float dt){
  if(screen==ready){
   float yaw=(held&KEY_R)?1.2f:(held&KEY_L)?-1.2f:0.f;
   if(showParts()||choosing()){
    unsigned slot=showParts()?parts.focus_slot():0;
    if(focused!=slot){
     if(!browser.focus(slot))browser.focus(0);
     focused=slot;closeup=false;
    }
    if(yaw)browser.orbit(-yaw*57.29578f*dt,0);
    browser.update(clamp(dt,0.f,.1f));
    if(k&KEY_Y)closeup=!closeup;
    float wanted=closeup?(browser.pose[4]<27?1.15f:1.35f):1.f;
    zoom+=clamp(wanted-zoom,-2.f*dt,2.f*dt);
   }else{
    if(focused!=~0u){orbit=homeAngle;closeup=false;focused=~0u;browser={};zoom=1;}
    if((k&KEY_Y)&&!briefing()&&!magazines()&&
       !(careerMenu()&&(!newName.empty()||!campaign.profile.magazine_covers.empty())))closeup=!closeup;
    orbit+=dt*yaw;
   }
   if(showcase)tunnel.advance(dt,showParts()?parts.road_target():50.f);
  }
  if(!(race()&&engine.manual&&!engine.drag())&&(!showParts()||parts.page()!=nfsu::GaragePage::vinyl_layers)){
   if(k&KEY_ZR)music.skip(1);
   if(k&KEY_ZL)music.skip(-1);
  }
  if(race()&&(k&KEY_DDOWN)&&!engine.drag())stats=!stats;
  if(k&KEY_TOUCH){touchPosition t;hidTouchRead(&t);if(t.py>185)music.skip(t.px<160?-1:1);else if(race()&&!paused)raceKeys.view=true;}
  if(startNow)return startRace(movieAuto,false);
  if(race()&&engine.complete)return settle();
  finishing=race()&&engine.session->timing().outcome==nfsu::RaceOutcome::finished;
  if(finishing){
   paused=false;finishPhase.advance(dt);finishPhase.observe(true);return true;
  }
  if(screen==result){
   if(!raceNumber){
    if(k&KEY_A)return retry();
    if(k&(KEY_START|KEY_B))return false;
    return true;
   }
   if(confirmSeries){
    if(k&KEY_B)confirmSeries=false;
    else if(k&KEY_A){
     if(!record(false,true,true))return failed(campaign.error);
     confirmSeries=false;screen=ready;rows.clear();finishPhase={};
     standings=dropSeries=false;playlist40.choose(music.requested,false,true);entered=-1;
    }
    return true;
   }
   if(series.event&&(k&KEY_Y)){confirmSeries=true;return true;}
   if(series.event&&!standings&&(k&(KEY_A|KEY_B|KEY_START))){standings=true;return true;}
   if(k&KEY_X)return retry();
   if(k&(KEY_A|KEY_B|KEY_START)){
    if(campaign.catalog.free_drive()){playlist40.choose(music.requested,false,true);exitCode=9;return false;}
    if(!record(false))return failed(campaign.error);
    playlist40.choose(music.requested,false,true);screen=ready;rows.clear();finishPhase={};
    standings=dropSeries=false;
    if(briefing()&&campaign.profile.tournament.round)careerTrace("round saved %u",campaign.profile.tournament.round);
    else if(!careerMenu()&&!onMap()&&!magazines()&&!uniqueReward())return failed("Unsupported reward page");
   }
   return true;
  }
  if(race()){
   if(paused){
    if(confirmLeave){
     if(k&KEY_B){confirmLeave=false;return true;}
     if(!(k&KEY_A))return true;
     confirmLeave=false;k=KEY_B;
    }else if((k&KEY_B)&&campaign.profile.tournament.event){
     confirmLeave=true;return true;
    }
    if(k&KEY_Y)return retry();
    if(k&KEY_B){
     if(!raceNumber||campaign.catalog.free_drive()){exitCode=9;return false;}
     if(!record(true))return failed(campaign.error);
     paused=false;screen=ready;playlist40.choose(music.requested,false,true);motor.mute();
    }else if(k&(KEY_START|KEY_A))paused=false;
   }else if(k&KEY_START){paused=true;budget=0;}
   else if(k&KEY_X){automatic=!automatic;if(automatic)ensureGuide();}
   return true;
  }
  const bool left=stick<-80,right=stick>80;
  const bool prev=(k&KEY_DLEFT)||(left&&!wasLeft),next=(k&KEY_DRIGHT)||(right&&!wasRight);
  wasLeft=left;wasRight=right;
  if(careerMenu()&&finale40()){
   if(k&(KEY_A|KEY_B)){acknowledged40=true;hubRow=0;}
   return true;
  }
  if(careerMenu()&&info40.active()){
   if(k&KEY_B){info40.close();return true;}
   if(prev!=next&&info40.move(prev?-1:1))refreshInfo();
   return true;
  }
  if((k&KEY_START)&&campaign.catalog.free_drive()){exitCode=9;return false;}
  if((k&KEY_START)&&!buyPending){if(!campaign.flushSelection())return failed(campaign.error);return false;}
  if(choosing()){
   if(buyPending){
    if(speech.active())return true;
    if(!purchaseSpoken){purchaseSpoken=true;return hint(66);}
    if(!campaign.buy(choice))return failed(campaign.error);
    confirming=buyPending=purchaseSpoken=false;
    return true;
   }
   if(k&KEY_B){
    if(!confirming){exitCode=9;return false;}
    confirming=false;campaign.error.clear();careerTrace("buy cancel");
   }else if(k&KEY_A){
    if(playerName!=candidate().name)return true;
    if(!confirming){confirming=true;careerTrace("buy ask %s",playerName.c_str());}
    else{
     buyPending=true;careerTrace("buy confirmed %s",playerName.c_str());
    }
   }else if(prev!=next){
    confirming=false;campaign.error.clear();
    if(prev){if(choice)--choice;}
    else if(choice+1<campaign.catalog.starters().size())++choice;
   }
   return true;
  }
  if(showParts())return modify(k,prev,next);
  if(onMap()){
   if(k&KEY_B)return store(campaign.menu(false));
   if(k&KEY_A)return store(campaign.begin());
   if(prev!=next)return store(campaign.move(prev));
   return true;
  }
  if(careerMenu()){
   if(!newName.empty()){
    if(k&KEY_B){pendingProfile={};newName.clear();hubNotice.clear();return true;}
    if(k&KEY_A){
     nfsu::CareerProfileEntry e;Campaign::Profile next;
     if(pendingProfile.id){
      e=pendingProfile;
      if(!profiles44::retry(saves,e,campaign.catalog,next,campaign.error)){
       hubNotice=campaign.error;return true;
      }
     }else if(!profiles44::create(saves,newName,e,campaign.error,[&]{
      return saves.create_new_game_plus(newName,campaign.catalog,campaign.profile,e,next,campaign.error);
     })){
      hubNotice=campaign.error;pendingProfile=e;
      if(!e.id)newName.clear();
      return true;
     }
     nfsu::CareerSaveSession session;
     if(!session.load(e.base,campaign.catalog,next,campaign.error)){
      pendingProfile=e;hubNotice=campaign.error;return true;
     }
     profiles44::active=std::move(session);
     pendingProfile={};next.name=e.name;
     campaign.base=e.base;campaign.selectionDirty=false;campaign.publish(std::move(next));
     newName.clear();notice.clear();hubNotice.clear();hubRow=0;acknowledged40=false;
    }
    return true;
   }
   if(k&KEY_B){if(!campaign.flushSelection())return failed(campaign.error);exitCode=9;return false;}
   if(k)hubNotice.clear();
   const auto hub=careerHub();
   hubRow=hub.move(hubRow,prev!=next,int(bool(k&KEY_DDOWN))-int(bool(k&KEY_DUP)));
   using Action=CareerHub::Action;
   const auto action=hub.entry(hubRow).action;
   if((k&KEY_Y)||((k&KEY_A)&&action==Action::Magazines)){
    if(campaign.profile.magazine_covers.empty()){hubNotice="No magazine covers yet";return true;}
    auto copy=campaign.profile;
    return store(campaign.catalog.enter_magazine_album(copy,campaign.error)&&campaign.commit(std::move(copy)));
   }
   if((k&KEY_X)||((k&KEY_A)&&action==Action::Customize))return store(campaign.customize());
   if((k&KEY_A)&&(action==Action::Rankings||action==Action::Statistics)){
    info40.open(action==Action::Rankings?nfsu::CareerInfoScreen::rankings:nfsu::CareerInfoScreen::statistics);
    refreshInfo();return true;
   }
   if((k&KEY_A)&&action==Action::Save){
    hubNotice=campaign.commit(campaign.profile)?"Game saved":campaign.error;return true;
   }
   if((k&KEY_A)&&action==Action::NewGamePlus){
    newName=plusName(saves,campaign.error);if(newName.empty())hubNotice=campaign.error;
    return true;
   }
   return !(k&KEY_A)||action!=Action::Race||store(campaign.menu(true));
  }
  if(magazines()){
   if(!press.active())press.reset(campaign.profile);
   if(!press.active()){
    auto copy=campaign.profile;
    return store(campaign.catalog.dismiss_magazines(copy,campaign.error)&&campaign.commit(std::move(copy)));
   }
   if(k&(KEY_A|KEY_B)){
    auto copy=campaign.profile;auto staged=press;
    bool ok=(k&KEY_B)?staged.back(campaign.catalog,copy,campaign.error):staged.accept(campaign.catalog,copy,campaign.error);
    if(!ok)return failed(campaign.error);
    if(!staged.active()&&!campaign.commit(std::move(copy)))return failed(campaign.error);
    press=std::move(staged);reflect();
   }else if(prev!=next)press.move(prev?-1:1);
   else if(k&(KEY_DUP|KEY_DDOWN))press.move_vertical(k&KEY_DUP?-1:1);
   return true;
  }
  if(briefing()){
   // Leaving round zero after a series reset is also a real exit.
   const auto leaveBriefing=[&](){
    if(!store(campaign.briefingBack()))return false;
    gridStream.leave();return true;
   };
   if(dropSeries){
    if(k&KEY_B)dropSeries=false;
    else if(k&KEY_A){dropSeries=false;return leaveBriefing();}
    return true;
   }
   if((k&KEY_DDOWN)&&isDriftCard()){gcChoice=!gcChoice;return true;}
   if((k&KEY_Y)&&canSelectGearbox()){manualChoice=!manualChoice;return true;}
   if((k&KEY_B)&&campaign.profile.tournament.round){dropSeries=true;return true;}
   if(k&KEY_B){speech.stop();return leaveBriefing();}
   if(prev!=next)return store(campaign.difficulty(prev));
   if(k&(KEY_A|KEY_X)){
    if(!campaign.catalog.pending_movie(campaign.profile,true).empty()){movieConfirmed=true;movieAuto=bool(k&KEY_X);return true;}
    return startRace(bool(k&KEY_X),true);
   }
   return true;
  }
  return failed("Unexpected career page");
 }
