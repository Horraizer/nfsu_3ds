// Reuse the same scene, motion, interpolation and grounding as the other ports.
// Expose only this translation unit's asset decoder for the portable cache.
#include "nfsu/draw_commands.h"
#include "nfsu/race_session.h"
#define private public
#include "nfsu/start_crowd.h"
#undef private
#include "opening.h"
#include "start_crowd22.cpp"
#include "crowd22.h"
#include <cstdio>
#include <set>
#include "nfsu/race_setup.h"
#ifdef EXPORT_BANK
#include "grid.h"
#include "league.h"
#include "nfsu/posix_file_system.h"
#endif
namespace opening {
using namespace nfsu;
using namespace std;
using U=unsigned;
struct Key {U track,id,offset;};
struct Header {U tag=0x1233464f;U sizes[10]{};U ids[10][64]{};U total=0;Key records[768]{};};
static void check(bool ok){if(!ok)throw runtime_error("start cache");}
struct Cache {
 FILE* f;
 template<class T>void data(T* values,size_t n){
    static_assert(is_trivially_copyable_v<T>);
    if(!n)return;
#ifdef EXPORT_BANK
    check(fwrite(values,sizeof(T),n,f)==n);
#else
    check(fread(values,sizeof(T),n,f)==n);
#endif
 }
 template<class T>void one(T& t){data(&t,1);}
 template<class T>void many(vector<T>& v,U max=65536){
    U n=v.size();one(n);check(n<=max);v.resize(n);
    if(n*sizeof(T)<1024){data(v.data(),n);return;}
    U off=ftell(f)+4;
#ifdef EXPORT_BANK
    static map<string,U> bank;
    auto ref=bank.emplace(string(reinterpret_cast<const char*>(v.data()),n*sizeof(T)),off);
    U loc=ref.first->second;one(loc);
    if(ref.second)data(v.data(),n);
#else
    U loc;one(loc);check(loc<=off);
    if(loc!=off)check(fseek(f,loc,SEEK_SET)==0);
    data(v.data(),n);
    if(loc!=off)check(fseek(f,off,SEEK_SET)==0);
#endif
 }
 template<class T>void count(vector<T>& v,U max){
    U n=v.size();one(n);check(n<=max);v.resize(n);
 }
 void io(StartCrowd::Data& d,vector<PixelMap>& paint){
    one(d.post_go_frames);one(d.go_frame);one(d.release_frame);one(d.animated_slots);
    one(d.release_cars);many(d.camera_poses);many(d.car_poses);many(d.car_travel);
    vector<U> cuts(d.camera_cuts.begin(),d.camera_cuts.end());many(cuts);d.camera_cuts.assign(cuts.begin(),cuts.end());
    U cars=bool(d.car_keys);one(cars);
    if(cars){
#ifdef EXPORT_BANK
        auto keys=make_shared<RoadStartCarKeys>(*d.car_keys);
#else
        auto keys=make_shared<RoadStartCarKeys>();
#endif
        for(auto& v:keys->slots)many(v);
        d.car_keys=keys;
    }
    count(d.clips,64);
    for(auto& c:d.clips){
        one(c.speed);many(c.mesh.vertices);many(c.mesh.indices,262144);many(c.mesh.textures);
        count(c.mesh.materials,128);
        for(auto& m:c.mesh.materials){one(m.first_index);one(m.index_count);one(m.texture_slot);}
        many(c.skeleton.inverse,256);many(c.skeleton.parent,256);
        count(c.frames,2048);check(!c.frames.empty());
        vector<eagl::Pose> flat;
#ifdef EXPORT_BANK
        for(auto& p:c.frames)flat.insert(flat.end(),p.begin(),p.end());
#endif
        many(flat,256*2048);auto bones=c.skeleton.parent.size();
        check(bones&&flat.size()==bones*c.frames.size());
#ifndef EXPORT_BANK
        for(U i=0;i<c.frames.size();++i)c.frames[i].assign(flat.begin()+i*bones,flat.begin()+(i+1)*bones);
#endif
        c.pose=c.frames.front();c.world.resize(c.pose.size());c.skin.resize(c.pose.size());
        c.vertices.reserve(c.mesh.vertices.size());
    }
    count(d.actors,64);U draws=0;
    for(auto& a:d.actors){
        one(a.local);U ix=a.clip;one(ix);a.clip=ix;
        U starter=a.starter;one(starter);a.starter=starter!=0;
        a.first_draw=draws;a.draws=d.clips.at(ix).mesh.materials.size();draws+=a.draws;
    }
    d.commands.owning_draws().resize(draws);
#ifdef EXPORT_BANK
    for(auto& t:d.textures.textures)if(t.valid){
        PixelMap p{t.hash,t.width,t.height,{}};
        check(p.w>=8&&p.h>=8&&!(p.w&(p.w-1))&&!(p.h&(p.h-1)));
        const U shrink=p.w>=256&&p.h>=256?2u:1u;
        p.w/=shrink;p.h/=shrink;
        p.pixels.resize(p.w*p.h);
        auto inter=[](U v){return (v&1)|((v&2)<<1)|((v&4)<<2);};
        for(U y=0;y<p.h;y++)for(U x=0;x<p.w;x++){
            unsigned v[4]{};
            for(U j=0;j<shrink;j++)for(U i=0;i<shrink;i++){
                auto o=((y*shrink+j)*t.width+x*shrink+i)*4;
                for(U k=0;k<4;k++)v[k]+=t.rgba[o+k];
            }
            for(auto& u:v)u=(u+shrink*shrink/2)/(shrink*shrink);
            U j=y;
            p.pixels[(j&~7u)*p.w+(x&~7u)*8+inter(x)+2*inter(j)]=
              ((v[0]>>3)<<11)|((v[1]>>3)<<6)|((v[2]>>3)<<1)|(v[3]>>7);
        }
        paint.push_back(move(p));
    }
#endif
    count(paint,128);
    for(auto& m:paint){one(m.id);one(m.w);one(m.h);many(m.pixels,1024*1024);check(m.w*m.h==m.pixels.size());}
    U tail=0x09234fab;one(tail);check(tail==0x09234fab);
 }
};
#ifdef EXPORT_BANK
int export_all(const filesystem::path& root){
    Header h;
    auto& fs=posix_file_system();
    for(const auto& c:file_chunks(fs,root/"Global/INGAMEB.BUN"))if(c.id==0x34036){
        auto bytes=read_range(fs,root/"Global/INGAMEB.BUN",c.at,c.end-c.at);
        eagl::View b(bytes);U off=96;
        for(U i=0;i<10;i++){
            h.sizes[i]=b.u32(4*i);check(h.sizes[i]&&h.sizes[i]<=64);
            for(U j=0;j<h.sizes[i];j++,off+=4)h.ids[i][j]=b.u32(off);
        }
    }
    check(h.sizes[9]>0);
    string err;
    auto out=fopen("bank12.raw","wb");check(out);Cache io{out};io.one(h);
    set<pair<U,U>> done;
    for(auto slot:league::slots){
        if(slot.track>=1200&&slot.track<1300)continue;
        const U event=slot.event,rnd=slot.round;
        SupportedRaceSelection r;check(supported_race_selection(event,rnd,r));
        auto track=r.slot.track;
        set<U> ids;
        if(event==0||slot.track>=1300)ids.insert(event?kFirstDriftStartScene:2338);
        else{
            for(unsigned position=1;position<=slot.racers;position++){
                U list=road_start_playlist(slot.racers,position);
                check(list<10);
                ids.insert(h.ids[list],h.ids[list]+h.sizes[list]);
            }
        }
        check(!ids.empty());
        for(U id:ids)if(done.emplace(track,id).second){
            StartCrowd a;
            if(!a.load(fs,root,err,id,track,r.region))throw runtime_error(to_string(track)+" "+to_string(id)+" "+err);
            auto& d=*a.data_;
            U off=ftell(out);check(h.total<768);h.records[h.total++]={U(track),id,off};
            vector<PixelMap> paint;
            io.io(d,paint);
            printf("track %u id %u actors %zu clips %zu textures %zu bytes %ld\n",U(track),id,d.actors.size(),d.clips.size(),paint.size(),ftell(out)-off);fflush(stdout);
        }
    }
    while(ftell(out)%16)fputc(0,out);
    rewind(out);io.one(h);check(fclose(out)==0);return 0;
}
#endif
}
#ifdef EXPORT_BANK
int main(int argc,char** argv)try{return argc==2?opening::export_all(argv[1]):2;}catch(std::exception& e){fprintf(stderr,"ERROR %s\n",e.what());return 1;}
#endif

#ifndef EXPORT_BANK
namespace opening {
bool Starter::load(const filesystem::path& path,RaceSession& s,U event,U track,U slot,string& err){
 try{
    auto file=unique_ptr<FILE,int(*)(FILE*)>(fopen((path/"opening.bin").string().c_str(),"rb"),fclose);
    check(bool(file));
    setvbuf(file.get(),nullptr,_IOFBF,32768);
    Cache io{file.get()};Header h;io.one(h);check(h.tag==0x1233464f&&h.total<=768);
    id=event?kFirstDriftStartScene:2338;
    if(event&&!s.is_drift()){
        U list=road_start_playlist(s.rival_count()+1,slot);
        check(h.sizes[list]&&h.sizes[list]<=64);
        id=h.ids[list][race_random_index(s.world_random_state(),h.sizes[list])];
    }
    for(U i=0;i<h.total;i++)if(h.records[i].track==track&&h.records[i].id==id){
        check(fseek(file.get(),h.records[i].offset,SEEK_SET)==0);
        crowd=make_unique<StartCrowd>();io.io(*crowd->data_,paint);
        return true;
    }
    err="opening missing "+to_string(track)+"/"+to_string(id);return false;
 }catch(const exception& x){err=x.what();return false;}
}
bool Starter::begin(RaceSession& s,string& err,U player){
 auto c=crowd->clock();
 if(!c.release||c.go<=c.release||c.end<c.go){err="opening clock";return false;}
 const float sec=float(double(c.release)/30);
 const float count=float((double(c.go)/30-double(c.release)/30)*double(1.F/3.F));
 if(!s.start(err,nullptr,count,sec,c.animated_slots,float(double(c.end)/30)))return false;
 if(c.car_keys){
    auto motion=make_road_start_motion(s.course(),c.car_keys,err);if(!motion)return false;
    s.set_road_start_motion(move(motion));
 }
 for(U i=0;i<=s.rival_count();++i){
    U slot=i?i+(i>=player):player;
    if(!(c.animated_slots&(1u<<(slot-1))))continue;
    auto& actor=i?s.rival(i-1):s;VehicleVec3 pos;PlayerRigidMatrix matrix;
    if(!place_road_start_car(s.course(),actor.spec(),c.release_cars[slot-1],pos,matrix,err))return false;
    s.set_road_release_pose(i,pos,matrix);
 }
 return true;
}
void Starter::frame(const RaceSession& s,float ox,float oy){
 if(!crowd)return;
 crowd->frame(s);
 (void)ox;(void)oy;
}
unsigned Starter::pack22(float ox,float oy,const float* planes){
 if(!crowd||!crowd->visible())return 0;
 auto& d=*crowd->data_;
 unsigned culled=0;
 for(auto& c:d.clips)c.safe22=extent22(c);
 bool build=indices.empty();
 U offset=0,part=0;
 for(auto& a:d.actors){
    auto& c=d.clips[a.clip];
    auto m=d.commands.owning_draws()[a.first_draw].placement.rows;
    bool skip=!build&&outside22(c,m,ox,oy,planes);
#ifndef CHECK22
    if(skip){
        for(unsigned i=0;i<c.mesh.materials.size();++i){
            auto& rec=parts[part++];
            rec.start=rec.end=offset;
        }
        offset+=c.mesh.vertices.size();++culled;continue;
    }
#endif
    if(!c.ready22){
        skin_mesh(c.mesh,c.skin,c.vertices);
        c.ready22=true;
    }
    if(build){
        check(offset+c.vertices.size()<65536);
        vertices.resize(offset+c.vertices.size());
        for(const auto& material:c.mesh.materials){
            auto hash=c.mesh.textures.at(material.texture_slot);
            U tx=paint.size();while(tx&&paint[tx-1].id!=hash)--tx;
            check(tx>0);parts.push_back({tx-1,U(indices.size()+material.first_index),U(material.index_count)});
        }
        for(auto ix:c.mesh.indices)indices.push_back(ix+offset);
    }
    const U start=offset;
    short lo[3]={32767,32767,32767},hi[3]={-32768,-32768,-32768};
    for(auto& v:c.vertices){
        auto pos=[&](int i,float base){return short(lroundf((m[i]*v.px+m[4+i]*v.pz+m[8+i]*v.py+(m[12+i]-base))*32));};
        vertices[offset++]={pos(0,ox),pos(1,oy),pos(2,0),1,short(lroundf(v.u*1024)),short(lroundf(v.v*1024)),0xffffffff};
        const auto& p=vertices[offset-1];
        lo[0]=min(lo[0],p.x);lo[1]=min(lo[1],p.y);lo[2]=min(lo[2],p.z);
        hi[0]=max(hi[0],p.x);hi[1]=max(hi[1],p.y);hi[2]=max(hi[2],p.z);
    }
    for(U i=0;i<c.mesh.materials.size();++i){
        auto& rec=parts[part++];
        rec.start=start;rec.end=offset;
#ifdef CHECK22
        if(skip){
          bool out=false;
          for(unsigned j=0;j<4;++j){
            auto q=planes+4*j;
            float edge=q[3]*32;
            for(unsigned k=0;k<3;k++)edge+=q[k]*(q[k]<0?lo[k]:hi[k]);
            if(edge<0)out=true;
          }
          check(out);rec.end=rec.start;
          if(!i)++culled;
        }
#endif
        copy_n(lo,3,rec.lo);copy_n(hi,3,rec.hi);
    }
 }
 check(offset==vertices.size()&&part==parts.size());
 return culled;
}
}
#endif
