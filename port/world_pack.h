#pragma once
#include "nfsu/race_session.h"
#include "nfsu/intro_ai.h"
#include "route_pack.h"
namespace nfsu {
// File format for the owner's preloaded free-drive props. This uses the
// existing world adapter so the runtime contact queue is unchanged.
struct RaceWorldContactProbe {
    static unsigned tail(const RaceSession& s){return s.traffic_scene_tail_;}
    static float end(const RaceSession& s){return s.road_scene_end_;}
    template<bool save,class T>static bool hull(FILE* f,T& h) {
        using namespace square;
        if(!sequence<save>(f,h.points,256))return false;
        U32 n=h.neighbors.size();
        if(!block<save>(f,&n)||n>256)return false;
        if constexpr(!save)h.neighbors.resize(n);
        for(auto& a:h.neighbors)if(!sequence<save>(f,a,256))return false;
        return true;
    }
    template<bool save>static bool scenery(FILE* f,VehicleTrackCourse& c) {
        using namespace square;
        U32 n=c.world_objects.size();
        if(!block<save>(f,&n)||n>256)return false;
        if constexpr(!save)c.world_objects.resize(n);
        for(auto& a:c.world_objects){
            if(!block<save>(f,&a.type)||!block<save>(f,&a.name)||!block<save>(f,&a.shape)||
               !block<save>(f,&a.model)||!block<save>(f,&a.transform)||!hull<save>(f,a.hull)||
               !block<save>(f,&a.fixed_collision)||!block<save>(f,&a.default_shape))return false;
        }
        return true;
    }
    template<bool save>static bool props(FILE* f,RaceProps& p){
        using namespace square;
        U32 n=p.objects_.size();
        if(!block<save>(f,&n)||n>512)return false;
        if constexpr(!save)p.objects_.resize(n);
        size_t biggest=0;
        for(auto& a:p.objects_){
            auto& state=a.state;
            if(!block<save>(f,&a.section)||!block<save>(f,&a.instance)||!block<save>(f,&a.model)||
               !block<save>(f,&a.sound_material)||!block<save>(f,&a.spec)||!block<save>(f,&a.placement_bounds)||
               !block<save>(f,&a.box.low)||!block<save>(f,&a.box.high)||!hull<save>(f,a.box)||
               !block<save>(f,&a.mesh_to_body)||!block<save>(f,&a.mirrored)||!block<save>(f,&a.bounds)||
               !block<save>(f,&a.proxy_id)||!block<save>(f,&a.lifetime)||!block<save>(f,&a.impact)||
               !block<save>(f,&a.sphere_radius)||!block<save>(f,&a.reclamation_exempt)||
               !block<save>(f,&state.rigid_body)||!block<save>(f,&state.position)||!block<save>(f,&state.orientation))return false;
            if constexpr(!save){
                a.body_id=a.proxy_id;a.points=a.box.points;
                state.rigid_orientation=state.orientation;state.rigid_body_ready=true;state.alternate_yaw_active=false;
                a.ground_contacts.reserve(a.points.size());
                biggest=std::max(biggest,a.points.size());
                p.widest_proxy_=std::max(p.widest_proxy_,a.placement_bounds[2]-a.placement_bounds[0]);
            }
        }
        if constexpr(!save){p.size_terrain_buffers(biggest);p.proxy_order_.resize(n);}
        for(auto& id:p.proxy_order_){
            U32 j=id;
            if(!block<save>(f,&j)||j>=n)return false;
            if constexpr(!save)id=j;
        }
        return true;
    }
    // Old world files only contain fixed hulls. Supplement them with the
    // motion records from the same track, rejecting mismatched object IDs.
    static bool motion(const std::filesystem::path& root,unsigned track,VehicleTrackCourse& c){
        const auto file=root/"Motion"/(std::to_string(track)+".bin");
        FILE* f=fopen(file.string().c_str(),"rb");
        if(!f)return false;
        auto get=[&](auto& x){return square::block<false>(f,&x);};
        unsigned count=0;
        bool ok=get(count)&&count==c.world_objects.size()&&count<=kRaceWorldObjectCapacity;
        static_assert(sizeof(VehicleWorldTrigger)==20);
        ok=ok&&square::sequence<false>(f,c.train_triggers,256)&&square::sequence<false>(f,c.plane_triggers,256);
        for(auto& a:c.world_objects){
            unsigned type=0,model=0;
            ok=ok&&get(type)&&get(model)&&type==a.type&&model==a.model&&
               get(a.motion_collision)&&get(a.path_cache)&&get(a.visual_motion)&&get(a.animation)&&
               get(a.animation_flags)&&get(a.animation_rate)&&get(a.animation_hold);
        }
        fclose(f);return ok;
    }
    static bool traffic(RaceSession& s,const std::filesystem::path& root,
            const std::vector<RaceTrafficSetup>& setup,unsigned density,std::uint32_t* random,std::string& error){
        s.world_track_caches_.resize(4+std::max(std::size_t(6),setup.size()));
        s.contact_traffic_epochs_.resize(setup.size());
        s.near_pass_cache_.resize(3+setup.size());
        if(!s.prepare_world_motion(root,error))return false;
        s.world_random_=random;
        s.traffic_=std::make_unique<RaceTraffic>();
        return s.traffic_->load(root,s.course_,setup,error,density,random,s.drag_);
    }
    static bool pre(RaceSession& s,IntroAiPlanner& ai,std::string& error,double interval){
        s.real_frame_seconds_=interval;
        s.update_start_stage();
        AiRoadCursor human;
        return s.recycle_traffic_before_controllers(ai.human_road_cursor(human)?&human:nullptr,error);
    }
    static bool restore(FILE* f,RaceSession& s){
        s.props_=std::make_unique<RaceProps>();
        s.contact_seed_=0x60000000U;
        return props<false>(f,*s.props_)&&fgetc(f)==EOF&&!ferror(f);
    }
};
}
