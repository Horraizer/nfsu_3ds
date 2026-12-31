#pragma once
// Independent engine envelopes, samples and playback positions. The local
// mixer only reads the rev timing published by Drive during the intro.
#include "nfsu/audio.h"
#include "nfsu/engine_audio.h"
#include "nfsu/traffic_audio.h"
namespace square {
struct RivalAudio {
 struct Info {const char* car;unsigned tier,group,params,bank[3][2];};
 struct Clip {vector<int16_t> data;unsigned start=0,end=0,rate=0;};
 struct Program {const Info* info=nullptr;Clip clip[2][4];};
 struct Voice {unsigned id=0,pos=0,inc=0;int gain=0;};
 struct Actor {
  shared_ptr<Program> program;
  audio::EngineAudioGraph graph[2];
  audio::EngineEnvelope env;
  audio::RemoteAudioPosition at;
  Voice voices[2][4]{};
  int gainA=0,gainB=0,balance=0;
  void reset(){
   env.reset();at={};
   for(auto& b:voices)for(auto& v:b)v={};
  }
  void load(ifstream& file,const Info& row,shared_ptr<Program> reuse){
   uint8_t params[100];
   if(!file.seekg(row.params)||!file.read((char*)params,100))throw runtime_error("engine parameters");
   env.configure(audio::engine_envelope_tuning(params,100));
   auto val=[&](int p){return max(0,int(int16_t(params[p]|(params[p+1]<<8))));};
   gainA=val(10);gainB=val(12);balance=val(60);
   auto sound=reuse?reuse:make_shared<Program>();
   for(unsigned k=0;k<2;k++){
    auto n=row.bank[k][1];
    if(!n||n>1048576)throw runtime_error("engine bank size");
    vector<uint8_t> bytes(n);
    if(!file.seekg(row.bank[k][0])||!file.read((char*)bytes.data(),n))throw runtime_error("engine bank");
    graph[k].load(bytes,row.group,row.tier);
    if(reuse)continue;
    auto b=audio::parse_abk(bytes);
    for(const auto& s:b.samples){
     if(!audio::engine_sample_rate(s.rate,true)||s.channels!=1||!s.index||s.index>4||!s.frames||s.frames>250000)
       throw runtime_error("engine format");
     auto& c=sound->clip[k][s.index-1];c.data.resize(s.frames);size_t done=0;
     audio::decode_bank_sample(bytes,s,[&](const uint8_t* p,size_t m){
      if((m&1)||done+m/2>c.data.size())throw runtime_error("engine data");
      memcpy(c.data.data()+done,p,m);done+=m/2;
     });
     c.start=s.loop_start;c.end=s.loop_end?s.loop_end:done;c.rate=s.rate;
     if(done!=s.frames||c.end>done||c.start>=c.end)throw runtime_error("engine loop");
    }
    for(auto& item:sound->clip[k])if(!item.end)throw runtime_error("empty engine");
   }
   if(!reuse)sound->info=&row;
   program=move(sound);
  }
 };
 vector<Actor> slots;
 audio::TrafficAudioRandom effects,world;
 void reset(){
  for(auto& a:slots)a.reset();
  effects={};world={};
 }
 unsigned load(const string& root,const Drive& d)try{
  slots.clear();
  if(d.drift()||d.grid.racers.empty()||d.grid.racers.size()>3)return 0;
  ifstream file(root+"actors33.bin",ios::binary);if(!file)return 0;
  static const Info table[]={
#include "actors33.inc"
  };
  struct Level {unsigned e,r,diff;int id,level;};
  static const Level levels[]={
#include "levels33.inc"
  };
  unsigned count=0;
  slots.resize(d.grid.racers.size());
  for(unsigned i=0;i<slots.size();i++){
   auto& car=d.grid.racers[i];
   int level=d.rivalAudio[i];
   if(level<0)for(auto& l:levels)
    if(l.e==d.event&&l.r==d.roundIndex&&l.diff==d.difficulty&&l.id==car.actor_id){level=l.level;break;}
   for(auto& row:table)if(car.car_type==row.car&&row.tier==unsigned(level)){
    shared_ptr<Program> reuse;
    for(auto& prev:slots)if(prev.program&&prev.program->info->group==row.group&&prev.program->info->tier==row.tier)reuse=prev.program;
    slots[i].load(file,row,reuse);++count;break;
   }
  }
  reset();return count;
 }catch(...){slots.clear();return 0;}
 void tick(Drive& drive){
  const auto& s=*drive.session;
  if(slots.empty())return;
  auto vec=[](auto p){return array<float,3>{float(p.x),float(p.y),float(p.z)};};
  auto& time=s.timing();
  float left=time.stage==RaceStage::countdown?
   s.timing_config().countdown_step_seconds*3.f-float(time.step_ticks-time.countdown_start_ticks)*.00025f:0.f;
  for(unsigned i=0;i<slots.size();i++){
   auto& a=slots[i];if(!a.program)continue;
   if(i>=s.rival_count()||time.outcome!=RaceOutcome::running){a.reset();continue;}
   auto& rival=s.rival(i);auto& car=rival.car();auto& model=rival.telemetry().model;auto& h=rival.spec().handling;
   audio::EngineEnvelopeInput in{};
   in.rpm=car.engine_rpm;in.maximum_rpm=h.max_rpm;in.drive_load=model.audio_transmitted_torque;
   in.throttle=model.throttle;in.brake=model.brake;in.handbrake=model.handbrake;
   in.gear=car.gear;in.game_state=int(time.stage);in.first_gear_ratio=h.gear_ratios[2];
   in.gear_ratio=h.gear_ratios[clamp(in.gear,0,int(nfsu::kVehicleGearSlots)-1)];
   in.dt=float(s.world_frame_seconds());
   const float ms=in.dt>0.f&&in.dt<=1.f?1000.f*in.dt:1000.f/60.f;
   audio::RemoteEngineContext ctx{&drive.revs[i],&effects,&world,left,drive.revsReady};
   auto ctl=a.env.tick(in,&ctx);
   a.at.tick(vec(car.position),vec(s.car().position),vec(s.camera().eye),vec(s.camera().forward),ms);
   auto gains=audio::remote_engine_audio_gains(a.gainA,a.gainB,a.balance,ctl.gain_boost,
    ctl.adaptive_blend,ctl.adaptive_offset,ctl.adaptive_balance_boost);
   auto gain=[&](int x){return unsigned(max(0,x)*int64_t(a.at.gain)>>15);};
   float doppler=isfinite(a.at.doppler)?clamp(a.at.doppler,.5f,2.f):1.f;
   for(unsigned k=0;k<2;k++){
    auto channels=a.graph[k].tick(ctl.rpm,ctl.load,ms,gain(gains[0]),gain(gains[1]),a.at.pan);
    for(unsigned j=0;j<4;j++){
     auto& sig=channels[j];auto& v=a.voices[k][j];
     if(sig.state!=1||sig.sample<1||sig.sample>4){v={};continue;}
     if(v.id!=sig.sample)v={unsigned(sig.sample),0,0,0};
     auto& c=a.program->clip[k][v.id-1];
     v.inc=unsigned(clamp<int>(sig.pitch_q12,128,16384)*doppler*c.rate/22050.f);
     v.gain=clamp<int>(sig.gain_q15,0,32767);
    }
   }
  }
 }
 void render(int* mix,unsigned len){
  for(auto& a:slots)if(a.program)for(unsigned k=0;k<2;k++)for(auto& v:a.voices[k]){
   if(!v.id)continue;
   const auto& c=a.program->clip[k][v.id-1];const unsigned end=c.end<<12;
   const unsigned loop=(c.end-c.start)<<12;
   if(!v.gain){
    v.pos+=v.inc*len;
    if(v.pos>=end)v.pos=(v.pos-end)%loop+(c.start<<12);
    continue;
   }
   for(unsigned i=0;i<len;i++){
    mix[i]+=(c.data[v.pos>>12]*v.gain)>>15;
    v.pos+=v.inc;
    if(v.pos>=end)v.pos=(v.pos-end)%loop+(c.start<<12);
   }
  }
 }
};
}
