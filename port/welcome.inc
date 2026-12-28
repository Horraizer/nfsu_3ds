                                bool intro_accepted=profile.page!=CareerPage::intro;
                                if(profile.page==CareerPage::intro) {
                                    frontend_clock.resume();double welcome_seconds=0;bool exit_selected=false,stick_was_horizontal=false;
                                    try {
                                        while(appletMainLoop()) {
                                            if(appletGetFocusState()!=AppletFocusState_InFocus){frontend_clock.resume();continue;}
                                            padUpdate(&pad);const auto pressed=padGetButtonsDown(&pad);
                                            if(pressed&(HidNpadButton_B|HidNpadButton_Plus))break;
                                            const auto stick=padGetStickPos(&pad,0);const bool horizontal=stick.x>16000||stick.x<-16000;
                                            if((pressed&(HidNpadButton_Left|HidNpadButton_Right)) || (horizontal&&!stick_was_horizontal))exit_selected=!exit_selected;
                                            stick_was_horizontal=horizontal;
                                            if(pressed&HidNpadButton_A){intro_accepted=!exit_selected;break;}
                                            const auto elapsed=frontend_clock.sample(armTicksToNs(armGetSystemTick()));
welcome_seconds+=elapsed/1000000000.0;
        art.record_underground_welcome(W,H,exit_selected,ui,
          static_cast<unsigned>(std::min(600.0,welcome_seconds*1200)));
        gpu.draw(ui);
       }
      }catch(...){throw;}
    }
