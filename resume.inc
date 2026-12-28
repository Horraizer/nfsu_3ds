                                    require(active_profile.has_value(),"Underground requires an active profile");
                                    require(action==FrontendAction::underground,"Go Underground action required");
                                    require(profiles44::active.load(active_profile->base,career,profile,frontend_error),frontend_error);
                                    profile.name=active_profile->name;
