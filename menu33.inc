  if(action==FrontendAction::options||action==FrontendAction::statistics){
   const bool stats=action==FrontendAction::statistics;
   CareerProfile summary;
   if(stats&&(!active_profile||!load_career(active_profile->base,*menu_catalog,summary,frontend_error))){
    menu.notice("Cannot read profile");continue;
   }
   unsigned row=0,section=0;
   bool* flags[]={&options33.manual,&options33.metric,&options33.hud,&options33.wet,&options33.cube,&options33.log};
   enter(stats?"statistics":"settings");
   while(appletMainLoop()){
    MultiplayerPanel box;
    if(stats){
     const auto& total=summary.statistics;
     box.title="Statistics";
     box.subtitle=active_profile->name+(total.partial_history?std::string("  Partial history"):std::string());
     box.controls="Left / Right  Page     B  Back";
     box.selected=~0u;
     auto n=[](auto k){return std::to_string(k);};
     if(!section){
      const auto distance=std::max(0.,std::min(total.metres,1.e12));
      box.rows={"Starts   "+n(total.starts),"Wins   "+n(total.wins),"Losses   "+n(total.losses),
                "Totalled   "+n(total.totalled),"Style   "+n(summary.style_points),
                "Distance   "+n((long long)(distance/(options33.metric?1000.:1609.344)))+(options33.metric?" km":" mi")};
     }else{
      const char* names[]={"Circuit","Sprint","Drag","Drift"};
      for(unsigned i=0;i<4;i++){
       const auto& m=total.modes[i];
       box.rows[i]=std::string(names[i])+"   "+n(m.wins)+" / "+n(m.starts);
      }
      box.notice="Wins / Starts";
     }
    }else{
     box.title="Options";box.subtitle="Game settings";
     box.controls="Left / Right  Change     B  Back";
     box.selected=row;
     box.rows={options33.manual?"Transmission   MANUAL":"Transmission   AUTO",
               options33.metric?"Speed   KM/H":"Speed   MPH",
               options33.hud?"Race HUD   ON":"Race HUD   OFF",
               options33.wet?"Wet reflections   ON":"Wet reflections   OFF",
               options33.cube?"Drift   GC":"Drift   SHARED",
               options33.log?"Driving log   ON":"Driving log   OFF"};
     if(row==0)box.notice="Drag uses D-pad Up / Down";
    }
    art.record_multiplayer(W,H,box,ui);gpu.draw(ui);
    padUpdate(&pad);
    const auto down=padGetButtonsDown(&pad);
    if(down&(KEY_START|KEY_B))break;
    if(!stats){
     if(down&KEY_DUP)row=(row+5)%6;
     else if(down&KEY_DDOWN)row=(row+1)%6;
    }
    if(down&(KEY_A|KEY_DLEFT|KEY_DRIGHT)){
     if(stats)section^=1;
     else *flags[row]=!*flags[row];
    }
   }
   if(!stats&&!options33.save())menu.notice("Unable to save options");
   logline("panel33 stats=%d page=%u flags=%d%d%d%d%d%d",int(stats),section,
    int(options33.manual),int(options33.metric),int(options33.hud),int(options33.wet),int(options33.cube),int(options33.log));
   #ifdef PAGES_TEST33
   if(!stats){event("done");return;}
   #endif
   stick_up=stick_down=false;
   continue;
  }
