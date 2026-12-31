#include "road_intervals.h"
// Host regression using the handheld Drive, bridge46 and core sources.
// Arguments: prepared RomFS root and the unpacked roads30 worlds directory.
#include "motor.h"
#include "traffic_recovery.h"
#include <iostream>
#include <stdexcept>

int main(int argc,char** argv) try {
    using namespace nfsu;
    if(argc==4) {
        const bool drag=std::string(argv[3])=="release";
        const bool timed=std::string(argv[3])=="clock";
        if(!drag&&!timed&&std::string(argv[3])!="recovery")throw std::runtime_error("unknown traffic check");
        const unsigned event=drag?29:78;
        square::GridStream stream;stream.next=480073511U;
        auto drive=std::make_unique<square::Drive>();
        drive->stream=&stream;drive->difficulty=2;drive->deferFirstStep=true;
        drive->tune=drag?VehicleUpgradeLevels{1,1,1,1,1,1,1,1,1,1,1}:
                         VehicleUpgradeLevels{2,2,3,2,2,2,3,3,2,1,1};
        const auto key=league::find(event,0)->grid;
        const auto bundle=std::string(argv[2])+"/"+std::to_string(key)+"/CIVIC/";
        if(!drive->init(bundle,event,"CIVIC",argv[1],(bundle+"world.bin").c_str()))
            throw std::runtime_error("recovery grid load: "+drive->error);
        if(timed){
            auto& session=*drive->session;
            if(!session.set_loading_elapsed_us(2699000))throw std::runtime_error("load interval");
            unsigned i=0;
            for(unsigned dt:roadIntervals) {
                if(!drive->step(square::pad(0,false,false),double(float(dt)/3600.F)))
                    throw std::runtime_error(drive->error);
                const auto state=session.world_random_state();
                if(i==526){
                    const auto& route=session.course().route;
                    const auto elapsed=session.start_scene_ticks();
                    if(route.laps!=1||route.event_laps!=2||!session.skip_start_cinematic()||
                       session.start_scene_ticks()!=elapsed)throw std::runtime_error("handheld release or setup laps");
                }
                if((i==513&&state!=1195308486U)||(i==514&&state!=2127424995U)||
                   (i==526&&state!=3420392670U)||(i==528&&state!=1880731475U))
                    throw std::runtime_error("handheld rev clock or gearbox divergence at "+std::to_string(i));
                ++i;
            }
            std::cout<<"PASS handheld intro including silent revs\n";
            return i==529?0:1;
        }
        auto step=[&](){
            if(!drive->step(square::pad(0,false,false)))throw std::runtime_error(drive->error);
        };
        if(drag)check_drag_release(*drive->session,drive->grid.position,step);
        else check_traffic_recovery(*drive->session,step);
        return 0;
    }
    if(argc!=3)throw std::runtime_error("expected RomFS and worlds roots");
    unsigned failures=0;
    for(unsigned event:{4U,63U}) {
        square::GridStream stream;
        auto drive=std::make_unique<square::Drive>();
        drive->stream=&stream;
        drive->difficulty=2;
        drive->deferFirstStep=true;
        const auto key=league::find(event,0)->grid;
        const auto bundle=std::string(argv[2])+"/"+std::to_string(key)+"/CIVIC/";
        if(!drive->init(bundle,event,"CIVIC",argv[1],(bundle+"world.bin").c_str()))
            throw std::runtime_error("grid load: "+drive->error);
        for(unsigned attempt=0;attempt<3;++attempt) {
            if(attempt==1&&!drive->reset())throw std::runtime_error("retry: "+drive->error);
            if(attempt==2) {
                drive->difficulty=1;
                if(!drive->configure(bundle,true))throw std::runtime_error("difficulty: "+drive->error);
            }
            const auto& session=*drive->session;
            if(!drive->drag()||session.traffic()||drive->grid.timed!=(event==63))
                throw std::runtime_error("expected empty DED1 and DED2 drag grids");
            const float step=session.timing_config().countdown_step_seconds;
            const bool immediate=session.timing().stage==RaceStage::countdown;
            if(!drive->firstStep(attempt?0:2100000))throw std::runtime_error(drive->error);
            while(session.timing().stage!=RaceStage::racing&&drive->frame<400)
                if(!drive->step(square::pad(0,false,false)))throw std::runtime_error(drive->error);
            // 60 Hz from first world step. No scene delay, even with a long load.
            const bool ok=immediate&&step==kRaceCountdownStepSeconds&&drive->frame==163
                &&session.timing().stage==RaceStage::racing;
            std::cout<<(ok?"PASS":"FAIL")<<" event "<<event<<" attempt "<<attempt
                     <<" step "<<step<<" GO frame "<<drive->frame<<'\n';
            if(!ok)++failures;
        }
    }
    return failures?1:0;
} catch(const std::exception& e) {
    std::cerr<<"FAIL "<<e.what()<<'\n';
    return 1;
}
