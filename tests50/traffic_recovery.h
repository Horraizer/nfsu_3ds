#pragma once
#include "nfsu/race_session.h"
#include "nfsu/player_powertrain.h"
#include <cmath>
#include <iostream>
#include <stdexcept>

template<class Step>
void check_drag_release(nfsu::RaceSession& session,unsigned player_grid,Step step) {
    using namespace nfsu;
    // Two PC 599FC0 calls on the reverse crossing of event 29.
    if(!ai_traffic_placement_window(207.17657470703125F,1015.3233F,1015.3233F,90.92F,298.09656F)||
        ai_traffic_placement_window(207.1993408203125F,1015.30054F,1015.30054F,90.93F,298.12936F)||
        ai_traffic_placement_window(0,10,12,0,0)||ai_traffic_placement_window(2,10,12,0,0)||
        !ai_traffic_placement_window(1,10,12,0,0))
        throw std::runtime_error("crossing window rounding or endpoints changed");
    if(!session.traffic()||session.timing().stage!=RaceStage::none||
       session.rival_count()!=3||!player_grid||player_grid>4)
        throw std::runtime_error("unexpected drag grid");
    for(unsigned frame=0;frame<400;++frame) {
        auto expected=session.world_random_state();
        session.update_start_stage();
        if(session.timing().stage==RaceStage::countdown) {
            // Inspect the release before the planner consumes the same stream.
            for(unsigned rank=1,rival=0;rank<=4;++rank) {
                const auto& racer=rank==player_grid?session:session.rival(rival++);
                PlayerGearState gearbox;
                player_gear_seed(gearbox,expected);
                expected=gearbox.rng_state;
                if(racer.car().transmission.rng_state!=expected)
                    throw std::runtime_error("drag gearbox initialization out of grid order");
            }
            if(session.world_random_state()!=expected)
                throw std::runtime_error("wrong world stream at animation release");
            session.update_start_stage();
            if(session.world_random_state()!=expected)
                throw std::runtime_error("initialized drag gearboxes twice");
            // At the next junction slot 55 follows 54 at a gap over 60 m.
            // 454544 must not force zero time to contact for a distant leader.
            const auto& car=session.traffic()->actors().at(5);
            bool cruising=false;
            for(unsigned i=0;i<160&&session.timing().stage==RaceStage::countdown;++i) {
                step();
                const auto& n=car.neighbors;
                if(!car.active||car.action_owner.current.kind!=18||n.count<2||n.self_index!=1)continue;
                const auto& self=n.entries[1];
                const auto& leader=n.entries[0];
                const float gap=leader.distance-leader.half_extent[1]-self.distance-self.half_extent[1];
                if(leader.id!=5+4||gap<60.F||leader.relative_velocity[1]<-.01F)continue;
                if(car.action_speed.speed<20.F||car.target_speed<20.F)
                    throw std::runtime_error("stop action braked for a distant non-closing leader");
                if(std::abs(leader.relative_velocity[1])<.01F){cruising=true;break;}
            }
            if(!cruising)throw std::runtime_error("missing equal-speed stop action sample");
            std::cout<<"PASS drag release world state "<<expected<<'\n';
            return;
        }
        step();
    }
    throw std::runtime_error("drag release timeout");
}

// Seeded CIVIC grid, event 78. Exercise both the host and the handheld owner.
template<class Step>
void check_traffic_recovery(const nfsu::RaceSession& session,Step step) {
    using namespace nfsu;
    if(!session.traffic())throw std::runtime_error("missing traffic");
    const auto& owner=*session.traffic();
    const auto& car=owner.actors().at(8);
    const auto count=owner.spawns;
    if(!car.active||car.cursor.route!=23||car.cursor.point!=45||car.lane!=0)
        throw std::runtime_error("unexpected initial side-road slot");
    bool armed=false,recovered=false;
    for(unsigned frame=0;frame<1200;++frame) {
        const auto tick=session.timing().step;
        step();
        const auto& p=car.car.position;
        if(!car.active||car.crash_stop||owner.spawns!=count||car.registration!=9)
            throw std::runtime_error("traffic hit the barrier or was recycled during the scene");
        if(armed) {
            if(car.ground_reset_pending||!car.impacted||car.activations!=2||
               car.cursor.route!=18||car.lane!=0||std::abs(p.x+174.29)>.1||
               std::abs(p.y+902.61)>.1||std::abs(car.motion.speed-24.5865F)>.001F)
                throw std::runtime_error("expected road reset and rigid mover on the next frame");
            recovered=true;armed=false;
        }
        if(car.ground_reset_pending) {
            if(recovered||car.impacted||car.activations!=1||car.cursor.route!=18||
               p.x>=-699||((tick+7)&31)!=0)
                throw std::runtime_error("unexpected topology miss or premature contact");
            armed=true;
        }
        if(session.timing().stage==RaceStage::racing) {
            // GNDE69 59816: first GO sample after the original reset.
            if(!recovered||car.impacted||std::hypot(p.x+176.2159,p.y+913.9058)>4.)
                throw std::runtime_error("side-road car did not resume normal motion by GO");
            std::cout<<"PASS recovered side-road traffic at GO "<<p.x<<" "<<p.y<<'\n';
            return;
        }
    }
    throw std::runtime_error("traffic recovery GO timeout");
}
