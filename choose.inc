                const auto choose_profile=[&](bool startup=false) {
                    const auto& catalog=*menu_catalog;

                    std::vector<CareerProfileEntry> entries;unsigned selected=0;
                    require(profiles.list(entries,selected,frontend_error),frontend_error);logline("profiles count=%u",unsigned(entries.size()));
                    for(auto& e:entries){if(e.saved_at.compare(0,4,"1980")<0)e.saved_at.clear();}std::string notice;
                    padUpdate(&pad);
                    while(appletMainLoop()) {
                        if(appletGetFocusState()!=AppletFocusState_InFocus){frontend_clock.resume();continue;}
                        const auto elapsed=frontend_clock.sample(armTicksToNs(armGetSystemTick()));
                        art.advance(float(elapsed/1000000000.0));
    art.record_profiles(W,H,entries,selected,notice,ui);
    if(music.current()>=0)art.append_song_card(W,H,menu,ui);
    gpu.draw(ui);
                            padUpdate(&pad);const auto pressed=padGetButtonsDown(&pad);
                        if(startup&&(pressed&HidNpadButton_Plus))throw Cancel{};
                        if(pressed&(HidNpadButton_B|HidNpadButton_Plus)){event("ui.back");return false;}
                        if(!entries.empty()) {
                            if(pressed&(HidNpadButton_Up|HidNpadButton_StickLUp)){selected=(selected+unsigned(entries.size())-1)%unsigned(entries.size());event("ui.up");}
                            if(pressed&(HidNpadButton_Down|HidNpadButton_StickLDown)){selected=(selected+1)%unsigned(entries.size());event("ui.down");}
                        }
                        if((pressed&HidNpadButton_X)||((pressed&HidNpadButton_A)&&entries.empty())) {
                            const auto name=profile_name({},notice);
                            if(!name.empty()) {
                                CareerProfileEntry entry;
                                if(profiles44::create(profiles,name,entry,frontend_error,[&]{return profiles.create(name,catalog,entry,frontend_error);})) {
                                    active_profile=entry;event("ui.select");return true;
                                }
                                notice=frontend_error;
                                if(entry.id){
                                    require(profiles.list(entries,selected,frontend_error),frontend_error);
                                    for(unsigned i=0;i<entries.size();++i)if(entries[i].id==entry.id)selected=i;
                                }
                            }
                            continue;
                        }
                        if((pressed&HidNpadButton_A)&&!entries.empty()) {
                            CareerProfile probe;
                            if(!load_career(entries[selected].base,catalog,probe,frontend_error)||!profiles.select(entries[selected].id,frontend_error)){notice=frontend_error;continue;}
                            active_profile=entries[selected];event("ui.select");return true;
                        }
                    }
                    return false;
                };
