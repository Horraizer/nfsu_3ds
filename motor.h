#pragma once
#include "grid.h"
#include "drag_scale.h"
#include "league.h"
#include "tune.h"
#include "opening.h"
#include "nfsu/car_assets.h"
#include "nfsu/m3_handling.h"
#include "nfsu/m3_gtr.h"
#include <fstream>
#include "nfsu/race_setup.h"
#include "nfsu/drive_controls.h"
#include "nfsu/race_events.h"
#include "nfsu/race_finish_flow.h"
#include "nfsu/race_session.h"
#include "nfsu/race_crash_road.h"
#include "nfsu/steering.h"
#include "drift_mode.h"
#include "nfsu/ai_powertrain.h"
#include "nfsu/player_powertrain.h"
#include <cmath>
#include <memory>
#include "grid_random.h"
#include "nfsu/remote_engine_audio.h"
#include "nfsu/traffic_audio.h"
namespace square {
constexpr double dt=1./60.;
inline float ox=1400,oy=240,unit=32;
inline void origin(unsigned event,unsigned round=0){
    if(auto slot=league::find(event,round)){ox=slot->x;oy=slot->y;unit=slot->unit;}
}
struct Pose {float x,y,z,fx,fy,pitch,roll,speed;};
inline Pose pose(const VehicleState& s){
    const auto& q=s.orientation;
    float fx=1-2*(q.y*q.y+q.z*q.z),fy=2*(q.x*q.y+q.z*q.w),fz=2*(q.x*q.z-q.y*q.w);
    float d=std::max(.0001f,std::hypot(fx,fy));
    float left=2*(q.y*q.z+q.x*q.w),up=1-2*(q.x*q.x+q.y*q.y);
    return {float(s.position.x-ox),float(s.position.y-oy),float(s.position.z),fx/d,fy/d,
            std::atan2(fz,d),std::atan2(left,up),float(s.owner_speeds.magnitude)};
}
inline GamepadFrame pad(int axis,bool gas,bool brake,bool hand=false){
    GamepadFrame f{};
    auto& p=f.pads[0];p.connected=true;
    p.axes[static_cast<unsigned>(GamepadAxis::left_x)]=std::clamp(axis,-32768,32767);
    if(gas)p.buttons|=gamepad_button_bit(GamepadButton::trigger_right);
    if(brake)p.buttons|=gamepad_button_bit(GamepadButton::trigger_left);
    if(hand)p.buttons|=gamepad_button_bit(GamepadButton::face_south);
    return f;
}
inline bool fleetPlayer(const std::string& car){
    return car!="MIATA"&&car!="CIVIC"&&car!="GOLF"&&car!="NEON"&&car!="PEUGOT";
}
struct Drive {
    std::string world,driverName;
    VehicleSpec spec;
    float driftSteeringScale=1.F;
    VehicleTrackCourse course;
    std::unique_ptr<RaceCrashRoad> crashRoad;
    std::unique_ptr<RaceSession> session;
    unsigned frame=0;
    std::int64_t assistShiftAt=0;
    std::uint64_t impulses=0;
    std::string error;
    RaceFinishHold hold{};
    bool complete=false;
    // The device finishes binding scenery and audio before the first world tick.
    bool deferFirstStep=false;
    bool firstStep(std::uint64_t elapsedUs=0){
        if(!session||frame)return false;
        if(elapsedUs)session->set_loading_elapsed_us(elapsedUs);
        return step(pad(0,false,false));
    }
    Field grid;
    // Sound-only override for opponents retuned after reading the stock grid.
    std::array<int,3> rivalAudio{{-1,-1,-1}};
    GridStream* stream=nullptr;
    // 524240 chooses the rev pattern on the sound stream, but schedules
    // the next rev on the world stream. Run once per simulated frame even
    // with no output device or missing samples. The mixer reads these values.
    std::array<audio::RemoteRevScript,3> revs{};
    audio::TrafficAudioRandom revSound{};
    bool revsReady=false;
    void advanceRevs(RaceSession& s){
        revsReady=false;
        const auto& t=s.timing();
        if(!s.rival_count()||drift()||t.outcome!=RaceOutcome::running)return;
        const float left=t.stage==RaceStage::countdown?
            s.timing_config().countdown_step_seconds*3.F-float(t.step_ticks-t.countdown_start_ticks)*.00025F:0.F;
        // Only the final blend uses physical RPM and torque. Leave it to
        // EngineEnvelope, where the physical values are already available.
        if(t.stage!=RaceStage::prerace&&!(t.stage==RaceStage::countdown&&left>1.F))return;
        audio::TrafficAudioRandom schedule{s.world_random_state()};
        for(unsigned i=0;i<s.rival_count()&&i<revs.size();++i)
            revs[i].tick(int(t.stage),left,0,0,float(s.world_frame_seconds()),revSound,schedule);
        s.world_random_state()=schedule.state;
        revsReady=true;
    }
    std::array<unsigned,nfsu::kRaceTrafficCapacity> trafficMesh{};
    std::vector<nfsu::RaceTrafficSetup> bank;
    opening::Starter opening;
    RaceLiveClock clock;
    std::filesystem::path root;
    std::unique_ptr<IntroAiPlanner> ai;
    unsigned event=0,difficulty=1,roundIndex=0;
    bool quickRace=false;
    SupportedRaceSelection race{};
    std::string human;
    VehicleUpgradeLevels tune{};
    DriveControls controls;
    unsigned motionKey()const{return event>=14?race.slot.track*10+race.slot.direction:race.slot.track==1210&&!race.slot.direction?12100:race.slot.track;}
    bool manual=false,carriedUnlocks=false,m3=false;
    static bool manualMode(bool choice,bool isDrag){return choice&&!isDrag;}
    bool drag()const{return race.type==RaceType::drag;}
    bool drift()const{return race.type==RaceType::drift;}
    VehiclePose driftPose{};

    bool init(const std::string& bundle,unsigned number,const std::string& player,const char* data,const char* scenery){
        event=number;human=player;
        session.reset();ai.reset();course={};grid={};error.clear();
        root=data;world=scenery;
        if(!league::find(event,roundIndex)||!supported_race_selection(event,roundIndex,race)||race.slot.track!=league::find(event,roundIndex)->track||race.slot.direction!=league::find(event,roundIndex)->direction){error="missing event";return false;}
        origin(event,roundIndex);
        auto f=fopen((bundle+"contact.bin").c_str(),"rb");if(!f){error="missing contact";return false;}
        setvbuf(f,nullptr,_IOFBF,32768);
        bool ok=transfer<false>(f,course,spec,race.slot.laps,race.slot.direction,race.lap_skip);fclose(f);
        if(!ok){error="contact";return false;}
        if(drag()||manual)course.start.gearbox=VehicleGearbox::manual;
        driftPose={};
        if(drift()&&manual)driftPose.gearbox=VehicleGearbox::manual;
        if(drift()){
            f=fopen((bundle+"pose.bin").c_str(),"rb");if(!f)return false;
            ok=block<false>(f,&driftPose.ground)&&block<false>(f,&driftPose.heading)&&block<false>(f,&driftPose.speed);
            fclose(f);if(!ok)return false;
        }
        course.name="TRACKB"+std::to_string(race.slot.track)+".LZC";
        return configure(bundle);
    }
    bool configure(const std::string& bundle,bool sameRace=false){
        session.reset();ai.reset();grid={};error.clear();
        FILE* f=nullptr;
        const auto fieldName=event&&!drift()&&difficulty!=1?"field"+std::to_string(difficulty)+".bin":std::string("field.bin");
        f=fopen((bundle+fieldName).c_str(),"rb");if(!f)return false;
        bool ok=grid.io<false>(f);fclose(f);
        if(!ok){error="grid";return false;}
        if(carriedUnlocks&&difficulty==2&&drag())grid.cap=1.f;
        if(event&&fleetPlayer(human)){
            auto cfg=(root/"grids"/"1"/human/"player.bin").string();
            auto* player=fopen(cfg.c_str(),"rb");
            if(!player){error="player file";return false;}
            bool valid=RaceWorldContactProbe::hull<false>(player,grid.body)&&block<false>(player,&grid.camera)&&fgetc(player)==EOF&&!ferror(player);
            fclose(player);
            if(!valid){error="player hull";return false;}
        }
        bank.clear();
        for(unsigned i=0;i<trafficMesh.size();++i)trafficMesh[i]=i;
        if(stream&&!drift()){
            if(!grid.traffic.empty()&&!stream->prepare(root/"Global/GLOBALB.BUN")){error="traffic model table";return false;}
            bank=grid.traffic;
        }
#ifdef DRIFT_HISTORY_ONLY
        if(event&&!load_race_vehicle_spec(root/"Global/GLOBALB.BUN",human,tune,spec,error,drift(),difficulty))return false;
#else
        driftSteeringScale=1.F;
        if(event&&!load_race_vehicle_spec(root/"Global/GLOBALB.BUN",human,tune,spec,error,drift(),difficulty,nfsu::handheldDriftGc?&driftSteeringScale:nullptr))return false;
#endif
        if(m3){
            if(!event||human!=nfsu::kM3Carrier||!apply_m3_handling(spec,error))return false;
            fit_m3_hull(grid.body);
        }
        // The packed grid describes a stock player. The opening career
        // grids use adaptive rivals (validated by selectors.cpp). Keep
        // drag shift context and clutch settings from the authored grid.
        rivalAudio.fill(-1);
        if(event&&!drift()&&!grid.racers.empty()&&(fleetPlayer(human)||!performance_levels_equal(tune,{}))){
            const auto global=root/"Global/GLOBALB.BUN";
            auto table=load_car_type_table(global);
            std::ifstream in(global,std::ios::binary);
            if(!in||!table.ok()){error="rival records";return false;}
            for(auto& r:grid.racers){
                auto id=find_car_type(table,r.car_type);
                if(id==kNoCarType){error="unknown rival";return false;}
                std::array<unsigned char,kVehicleRecordSize> data{};
                in.seekg(std::streamoff(table.records[id].offset));
                if(!in.read(reinterpret_cast<char*>(data.data()),data.size())){error="short rival record";return false;}
                VehicleUpgradeLevels levels{};
                VehicleSpec tuned{};
                auto at=std::find_if(std::begin(league::tuned),std::end(league::tuned),[&](auto& item){
                    return item.e==int(event)&&item.r==int(roundIndex)&&item.id==int(r.actor_id);
                });
                if(at==std::end(league::tuned)){error="rival tuning";return false;}
                if(!adaptive_rival_setup(data.data(),data.size(),spec,tune,levels,tuned,error,at->selector))return false;
                if(drag()){
                    tuned.drag_shift_offsets=r.spec.drag_shift_offsets;
                    tuned.drag_clutch_scale=r.spec.drag_clutch_scale;
                }
                unsigned ri=unsigned(&r-grid.racers.data());
                if(ri<rivalAudio.size())rivalAudio[ri]=levels.engine_a;
                r.spec=tuned;
            }
        }
        return reset(sameRace);
    }
    bool reset(bool sameRace=true){
        session.reset();crashRoad.reset();ai=std::make_unique<IntroAiPlanner>();opening={};clock.reset();
        revs={};revSound={};revsReady=false;
        auto file=fopen(world.c_str(),"rb");if(!file)return false;
        setvbuf(file,nullptr,_IOFBF,32768);
        if(!RaceWorldContactProbe::scenery<false>(file,course)){fclose(file);error="scenery";return false;}
        if(!RaceWorldContactProbe::motion(root,motionKey(),course)){fclose(file);error="motion metadata";return false;}
        session=std::make_unique<RaceSession>(course,spec,live_race_steering(drift()),grid.body);
        session->set_player_name(driverName);assistShiftAt=0;
#ifndef DRIFT_HISTORY_ONLY
        if(drift()&&nfsu::handheldDriftGc)session->set_drift_steering_scale(driftSteeringScale);
#endif
        bool ok=RaceWorldContactProbe::restore(file,*session);fclose(file);
        if(!ok){error="props";return false;}
        if(!session->set_camera_table(grid.camera,error,0))return false;
        // set_camera_table replaces the chase state. Drift has no crash
        // camera to select the retail mover again, so finish setup here.
        session->use_retail_race_camera();
        const bool trial=race.type==RaceType::time_trial;
        if(trial&&(!grid.racers.empty()||grid.deadline<=0||!session->set_time_trial(grid.deadline,error)))return false;
        if(drag()&&(!session->set_drag(true,error,playerDragScale(quickRace,difficulty))||!controls.configure(default_drag_controls_config(),error)))return false;
        if(race.type==RaceType::lap_knockout&&!session->set_lap_knockout(true,error,race.slot.laps))return false;
        if(drift()){
            std::array<const VehicleHull*,4> hulls{};hulls[3]=&grid.body;
            if(!ai->load(root,{},hulls,true,race.slot.track,race.slot.direction,false,0,race.slot.laps,false,0,true,0)){error="drift finish planner";return false;}
            if(!opening.load(root,*session,event,race.slot.track,1,error)||
               !session->prepare_style(root,error,event)||
               !RaceWorldContactProbe::traffic(*session,root,{},1,ai->world_random(),error)||
               !session->start(error,&driftPose,grid.countdown,grid.cinematic,0,grid.end))return false;
            frame=0;impulses=0;hold={};complete=false;
            return deferFirstStep||firstStep();
        }
        std::array<const VehicleHull*,4> hulls{};hulls[3]=&grid.body;
        std::array<float,3> slip{};
        for(unsigned i=0;i<grid.racers.size();i++){
            float rating;
            hulls[i]=&grid.racers[i].hull;
            if(!ai_setup_performance(grid.racers[i].spec.handling,rating,slip[i]))return false;
        }
        if(!ai->load(root,grid.context,hulls,true,race.slot.track,race.slot.direction,drag(),grid.weight,race.slot.laps,race.lap_skip!=0,grid.selector,true,grid.decision)){
            error="ai";return false;
        }
        if(!trial){
            if(!session->set_planned_rivals(grid.racers,slip,error,grid.position))return false;
            session->enable_rival_physics_switching();
            if(!session->prepare_leaderboard(root,human,error))return false;
        }
        if(!session->prepare_style(root,error,event))return false;
        auto random=ai->world_random();if(!random)return false;
        *random=grid.seed;
        if(stream&&!stream->stage(event,race.slot.track,league::count(event)>1,race.slot.direction,grid.selector,bank,grid.traffic,trafficMesh,*random,error))return false;
        if(stream)revSound.state=stream->soundSeed;
        if(!RaceWorldContactProbe::traffic(*session,root,grid.traffic,std::max(1u,grid.selector),random,error))return false;
        crashRoad=std::make_unique<RaceCrashRoad>();
        if(!crashRoad->load(root,race.slot.track,race.slot.direction,course,spec.handling,grid.racers.empty()?nullptr:ai.get(),error)||
           !session->set_crash_camera(crashRoad.get(),kCrashCameraDefaultIntensity,race.slot.track,error))return false;
        if(!drag()&&!event){
            if(!opening.load(root,*session,event,race.slot.track,grid.position,error)||
               !session->start(error,nullptr,grid.countdown,grid.cinematic,0,grid.end)||
               (grid.spacing>0&&!session->stage_traffic_grid(grid.spacing,grid.clearance,error)))return false;
            if(grid.end>3*grid.countdown)session->set_traffic_scene_tail(unsigned(std::lround((grid.end-3*grid.countdown)*30)));
        }else{
            if(!session->prepare_road_grid(grid.spacing,grid.clearance,error))return false;
            if(drag()){
                // A drag without a traffic pool draws no scene. In particular,
                // DED1 can still carry the unrelated intro countdown.
                const bool hasTraffic=session->traffic()!=nullptr;
                float countdown=hasTraffic?grid.countdown:kRaceCountdownStepSeconds;
                unsigned tail=hasTraffic?grid.tail:0;
                if(stream&&hasTraffic){
                    if(!stream->dragClock(root,unsigned(grid.racers.size()+1),grid.position,
                                         session->world_random_state(),countdown,tail)){error="drag clock";return false;}
                }else if(!stream&&grid.timed)*random=grid.clockSeed;
                // The old packed field has no drag lead-in. Even a newly
                // packed clock can belong to a different playlist draw.
                // Use this grid's release-to-end interval and let firstStep
                // supply the measured loading time on a fresh traffic start.
                const float end=!sameRace&&hasTraffic?3.F*countdown+float(tail)/30.F:0.F;
                if(!session->start(error,nullptr,countdown,0,0,end))return false;
                if(tail)session->set_traffic_scene_tail(tail);
            }else if(!opening.load(root,*session,event,race.slot.track,grid.position,error)||
                     !opening.begin(*session,error,grid.position))return false;
        }
        if(sameRace)session->hold_traffic_for_restart();
        frame=0;impulses=0;hold={};complete=false;
        return deferFirstStep||firstStep();
    }
    const VehicleState& state()const{return session->car();}
    bool step(GamepadFrame f,double interval=dt){
        auto& s=*session;
        if(complete)return true;
        if(s.timing().outcome!=RaceOutcome::running){
            if(s.timing().outcome!=RaceOutcome::finished||!s.has_finish_driver()){
                complete=true;return true;
            }
            // RaceRun continues to sample the drift player's pad while
            // the finish driver controls motion. Keep the wheel history.
            if(!drift())f=pad(0,false,false);
        }
        f.time_us=std::uint64_t(frame)*1000000/60;
        if(!RaceWorldContactProbe::pre(s,*ai,error,interval))return false;
        bool history=s.timing().stage==RaceStage::countdown||s.timing().stage==RaceStage::racing;
        const bool solo=grid.racers.empty()||drift();
        if(solo&&s.timing().outcome==RaceOutcome::running){
            if(ai->prepare_held_grid(s))s.set_human_reset_source(ai->human_reset_source());
            if(!s.advance(f,error))return false;
        }else if(!race_car_held(s.timing())||drag()){
            RaceRivalPlans plans;
            if(!ai->plan(s,plans,drag()?controls.update_drag_lane(f,interval):DragLaneEvents{})){error="planner";return false;}
            for(unsigned i=0;i<plans.count;i++)plans.cars[i].throttle_cap=std::min(grid.cap,plans.cars[i].throttle_cap);
            s.set_human_reset_source(ai->human_reset_source());
            if(!s.advance_planned(f,plans,error))return false;
        }else{
            if(!ai->prepare_held_grid(s)){error="held";return false;}
            s.set_human_reset_source(ai->human_reset_source());
            if(!s.advance(f,error))return false;
        }
        if(!solo&&history&&!ai->sample_human_history(s,float(s.world_frame_seconds()))){error="history";return false;}
        complete=hold.observe(s.timing(),1,{{s.crash_camera_event(),0,0,0}});
        hold.advance(s.world_frame_seconds());
        advanceRevs(s);
        impulses+=s.prop_contacts().count;frame++;
        return true;
    }
};
}
