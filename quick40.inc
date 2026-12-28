// Swap just the two mode-dependent lists. Restore them on every return.
const bool garageEntry=action==FrontendAction::multiplayer;
const bool sandbox=garageEntry||action==FrontendAction::free_drive;
std::filesystem::path filename=active_profile->base;
auto* arcade=menu_catalog.get();
CareerProfile profile;
if(sandbox){
 std::uint32_t points46=0;
 if(!garageEntry){
  CareerProfile owner;
  if(!load_career(filename,*arcade,owner,frontend_error)){menu.notice(frontend_error);continue;}
  points46=owner.style_high_water;
#ifdef PRIZE46
  points46=99999999;
#endif
 }
 if(otherCourses.empty()){
  otherCars=arcade->starters();
  if(!arcade->enable_free_drive(root,frontend_error)){menu.notice(frontend_error);continue;}
  event("quick.catalog.ready");
 }else arcade->swap_lists40(otherCars,otherCourses);
 if(!quick.init(*arcade,points46)){
  arcade->swap_lists40(otherCars,otherCourses);
  menu.notice("Course list unavailable");continue;
 }
#ifdef PRIZE46
 static unsigned nextReward=0;
 quick.car=unsigned(arcade->starters().size())+nextReward++;
 require(quick.lockedBuild(*arcade),"missing unlocked prize");
 logline("prize46 select=%s",quick.reward(*arcade)->preset.c_str());
#endif
 enter(garageEntry?"custom":"quick");
 unsigned row=garageEntry?2:0;
 bool shop=garageEntry,launch=false;
 while(appletMainLoop()){
  MultiplayerPanel box;
  const auto& race=quick.route();
  const char* levels[]={"Easy","Medium","Hard"};
  box.title=garageEntry?"Customize Ride":"Quick Race";
  box.subtitle=garageEntry?"Quick Race garage":quick.groups[quick.mode].title;
  box.selected=row;
  if(quick.bmw(*arcade))box.rows[2]="BMW   M3 GTR";
  else if(const auto* reward=quick.reward(*arcade))box.rows[2]=reward->label;
  else{
   const auto& car=arcade->starters().at(quick.car);
   box.rows[2]=car.brand+"  "+(car.name=="PEUGOT"?std::string("206"):car.name);
  }
  if(garageEntry){
   box.rows[0]="Choose your car";
   box.rows[4]="Saved separately from Underground";
   box.controls="Left / Right  Car    A  Garage    B  Back";
  }else{
   box.rows[0]=std::string("Mode   ")+quick.groups[quick.mode].title;
   box.rows[1]=race.name+(race.reverse?"  (R)":"");
   box.rows[3]=std::string("Difficulty   ")+levels[quick.level];
   box.rows[4]=quick.groups[quick.mode].id==RaceType::drag?"Manual   D-pad Up / Down":
               options33.manual?"Manual   ZL / ZR":"Automatic";
   box.rows[5]="Start race";
   box.controls=quick.lockedBuild(*arcade)?"A  Race    B  Back":"A  Race    X  Garage    B  Back";
  }
  art.record_multiplayer(W,H,box,ui);gpu.draw(ui);
  padUpdate(&pad);auto k=padGetButtonsDown(&pad);
  if(k&KEY_B)break;
  if(!garageEntry){
   if(k&KEY_DUP)row=(row+5)%6;
   if(k&KEY_DDOWN)row=(row+1)%6;
  }
  if(k&(KEY_DLEFT|KEY_DRIGHT)){
   if(row==4&&quick.groups[quick.mode].id!=RaceType::drag)options33.manual=!options33.manual;
   else quick.move(row,bool(k&KEY_DLEFT),quick.total(*arcade));
  }
  if(quick.lockedBuild(*arcade))k&=~KEY_X;
  if(k&(KEY_A|KEY_X)){shop=garageEntry||bool(k&KEY_X);launch=true;break;}
 }
 if(!garageEntry&&!options33.save())menu.notice("Unable to save options");
 if(!launch){arcade->swap_lists40(otherCars,otherCourses);continue;}
#ifdef LOOP40
 filename="sdmc:/3ds/UG28Flow/Qaloop44e";
#endif
 if(!quick.setup(*arcade,profile,filename,shop,frontend_error)){
  arcade->swap_lists40(otherCars,otherCourses);
  menu.notice(frontend_error);continue;
 }
 logline("sandbox40 shop=%d car=%s event=%u round=%u",int(shop),profile.car.c_str(),
     unsigned(profile.selected_event),profile.tournament.round);
}else{
 auto& career=*menu_catalog;
#ifdef PLUS41
 filename="sdmc:/3ds/UG28Flow/qa46plus";
 require(profiles44::active.load(filename,career,profile,frontend_error),frontend_error);
 require(profile.driving_m3()&&profile.page==CareerPage::briefing&&profile.m3_body==647,"NG+ test setup");
#else
 #include "resume.inc"
#endif
}
