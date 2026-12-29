#include "nfsu/audio.h"
#pragma once
#include "nfsu/engine_audio.h"
#include "nfsu/collision_audio.h"
#include "nfsu/turbo_audio.h"
#include "nfsu/traffic_audio.h"
namespace square {
struct Effects {
 struct Sample {vector<int16_t> data;unsigned rate=0,begin=0,end=0;};
 struct Channel {Sample* src=nullptr;unsigned pos=0,inc=0;int gain=0;bool loop=false;};
 struct Group {
  audio::EngineAudioGraph graph;
  vector<int32_t> params;
  int state[4]{},sample[4]{};
  void reset(){graph.reset_effect();for(auto& s:state)s=0;}
 } spool,vent,nos,tyres[2],shifts[3];
 Sample pavement[5],gears[6];
 bool shifting[3]{};
 unsigned gearCount=0;
 Sample turbo[5],gas[4],hits[43];
 Channel channels[24+2*nfsu::kRaceTrafficCapacity];
 Sample signals[2];
 int lastSignal=0;
 void loadSignals(const unsigned char* p,size_t size){
  for(auto& clip:signals){
   if(size<8)throw runtime_error("cue header");
   unsigned n;
   memcpy(&clip.rate,p,4);memcpy(&n,p+4,4);p+=8;size-=8;
   if(!n||n>100000||!clip.rate||clip.rate>48000||size<2*n)throw runtime_error("cue data");
   clip.data.resize(n);memcpy(clip.data.data(),p,2*n);p+=2*n;size-=2*n;
  }
  if(size)throw runtime_error("cue size");
 }
 void signalChange(int value){
  if(lastSignal==value)return;
  lastSignal=value;
  if(value<1||value>4)return;
  auto& s=signals[value==4];
  if(!s.data.empty())channels[23]={&s,0,increment(s,4096),18022,false};
 }
 Sample scrape;
 unsigned playing[2]{~0u,~0u};
 unsigned grazes=0;
 audio::TurboSoundController control;
 audio::TrafficAudioRandom random;
 audio::CollisionGraph curves{};
 audio::CollisionScheduler collisions;
 audio::CollisionContact events[48];
 array<unsigned,29> counts{};
 bool active=false,used=false,venting=false,ready=false;
 unsigned cursor=0;
 struct PropPair {
  uint32_t id=UINT32_MAX;uint64_t step=0;float magnitude=0;
  unsigned sample=0;bool triggered=false;
 };
 array<PropPair,32> propPairs{};
 uint32_t voiceId[4]={UINT32_MAX,UINT32_MAX,UINT32_MAX,UINT32_MAX};
 uint64_t previousPropStep=0;
 void expireProps(){
  propPairs={};previousPropStep=0;
  for(unsigned j=0;j<4;++j){
   if(voiceId[j]!=UINT32_MAX)channels[6+j]={};
   voiceId[j]=UINT32_MAX;
  }
 }
 int peak[8]{};

 // racefx.bin contains nine original ABKs. Only the impact bank exceeds
 // 1 MiB, and only Xbox has an oversized external traffic bank. Match
 // the two upgrades to the same source edition before replacing stock.
 struct BankSizes {
  unsigned impact,traffic;
  uint32_t nitrous,nitrousHash,skid,skidHash;
 };
#if NFSU_3DS_EDITION == 1
 static constexpr BankSizes banks{1827148,505300,302508,0xaaddc855u,433620,0xb11cc5ddu};
#elif NFSU_3DS_EDITION == 2
 static constexpr BankSizes banks{1773644,761300,356652,0x5ed61293u,495316,0x70e9372eu};
#elif NFSU_3DS_EDITION == 3
 static constexpr BankSizes banks{1773132,1140308,532908,0xb47fd87fu,735828,0xdb50d58du};
#else
 static constexpr BankSizes banks{1048576,1048576,245932,0xc6648de4u,805456,0x93d8dbdfu};
#endif
 // The Xbox banks carry individually tuned sample rates. Preserve each
 // rate when computing the mixer step.
#if NFSU_3DS_EDITION == 3
 static constexpr unsigned maxEffectHz=48099,maxTrafficHz=48023;
#else
 static constexpr unsigned maxEffectHz=48000,maxTrafficHz=48000;
#endif
 #include "road_audio.h"
 int tyreUpgrade=0,nosUpgrade=0;
 // Older shared packs contain only the stock entries in racefx.bin.
 // Accept only the two matching retail upgrade banks, before decoding.
 bool upgradedBank(unsigned i,const string& root,vector<uint8_t>& data)const{
  if((i!=1||nosUpgrade<2)&&(i!=4||tyreUpgrade<2))return false;
  const char* name=i==1?"Sound/NOS/Nitrous_01_MB.abk":"Sound/SKIDS/SKID_PAV2_MB.abk";
#ifdef SHARED41
  auto bytes=soundBytes(string("reward:/")+name);
  if(bytes.empty())bytes=soundBytes(root+name);
#else
  auto bytes=soundBytes(root+name);
#endif
#if defined(__3DS__) && !defined(NFSU_3DS_EDITION)
  if(bytes.empty())bytes=soundBytes(string("sdmc:/3ds/SquareData/v2/")+name);
#endif
  if(bytes.size()!=(i==1?banks.nitrous:banks.skid))return false;
  uint32_t fingerprint=2166136261u;
  for(auto c:bytes)fingerprint=(fingerprint^c)*16777619u;
  if(fingerprint!=(i==1?banks.nitrousHash:banks.skidHash))return false;
  bytes.swap(data);return true;
 }
 void load(const char* path,unsigned level=0,const string& root={},const string& vehicle={},unsigned induction=0,int brand=-1,unsigned traffic=0){
  ready=false;
  for(auto& c:channels)c={};
  trafficVoices.clear();venting=false;
  auto variant=variantBank(root,vehicle,induction,brand);
  level=min(level,3u);
  ifstream f(path,ios::binary);
  auto read=[&](void* ptr,size_t n){if(!f.read((char*)ptr,n))throw runtime_error("fx read");};
  unsigned tag;read(&tag,4);if(tag!=0x3158465au)throw runtime_error("fx tag");
  audio::TurboSoundTuning tuning;
  read(&tuning,sizeof tuning);control.configure(variant.empty()?tuning:tune33);
  read(&curves,sizeof curves);
  for(unsigned i=0;i<9;++i){
   unsigned n;read(&n,4);
   if(!n||n>(i==2?banks.impact:1024*1024))throw runtime_error("fx size");
   if(i>=5&&i!=5+level){if(!f.seekg(n,ios::cur))throw runtime_error("shift seek");continue;}
   vector<uint8_t> data;
   if(!i&&!variant.empty()){
    if(!f.seekg(n,ios::cur))throw runtime_error("turbo seek");
    data.swap(variant);
   }else if(upgradedBank(i,root,data)){
    if(!f.seekg(n,ios::cur))throw runtime_error("effect seek");
   }else{data.resize(n);read(data.data(),n);}
   if(i==0){spool.graph.load_effect(data);vent.graph.load_effect(data);spool.params.resize(6);vent.params.resize(6);}
   if(i==1){nos.graph.load_effect(data);nos.params={0,22000,4096,0,0};}
   if(i==4)for(auto& axle:tyres){
    axle.graph.load_effect(data);
    axle.params={32766,32766,32766,0,0,0,0,0,4096,4096,4096,0,0,0};
   }
   if(i>=5){
    gearCount=level==3?5:2;
    for(auto& g:shifts)g.graph.load_effect(data);
    shifts[0].params={1,0,4096,0,0,0};
    shifts[1].params={1,0,4096,0,1,0};shifts[2].params={0,0,4096,0,0,0};
   }
   auto bank=audio::parse_abk(data);
   for(auto& a:bank.samples){
    if(!a.index||a.index>(i==0?4:i==1?3:i==2?42u:i==3?1u:i==4?4u:gearCount)||!a.frames||a.frames>180000||a.channels!=1||!a.rate||a.rate>maxEffectHz)throw runtime_error("fx sample");
    auto& c=i==0?turbo[a.index]:i==1?gas[a.index]:i==2?hits[a.index]:i==3?scrape:i==4?pavement[a.index]:gears[a.index];
    c.rate=a.rate;c.begin=a.loop_start;c.end=a.loop_end;c.data.resize(a.frames);
    size_t pos=0;
    audio::decode_bank_sample(data,a,[&](const uint8_t*p,size_t len){
      if(len%2||pos+len/2>c.data.size())throw runtime_error("fx pcm");
      memcpy(c.data.data()+pos,p,len);pos+=len/2;
    });
    if(pos!=a.frames||c.end>pos||(c.end&&c.begin>=c.end))throw runtime_error("fx loop");
   }
  }
  for(unsigned i=1;i<=4;i++)if(pavement[i].data.empty())throw runtime_error("skid");
  for(unsigned i=1;i<=gearCount;i++)if(gears[i].data.empty())throw runtime_error("shift");
  if(scrape.data.empty())throw runtime_error("fx scrape");
  if(!scrape.end){scrape.begin=0;scrape.end=scrape.data.size();}
#ifdef __3DS__
  {
   const auto cues=soundBytes(root+"cue32.bin");
   loadSignals(cues.data(),cues.size());
  }
#endif
  loadTraffic(root,traffic);
  ready=true;reset();
 }
 void reset(){
  if(!ready)return;
  for(auto& c:channels)c={};
  for(auto& actor:trafficVoices)actor.active=false;
  expireProps();cursor=0;
  playing[0]=playing[1]=~0u;grazes=0;
  collisions.clear();control.reset();active=used=venting=false;
  nos.reset();spool.reset();vent.reset();
  for(auto& g:tyres)g.reset();
  for(auto& g:shifts)g.reset();
  for(auto& v:shifting)v=false;
 }
 static unsigned increment(const Sample& c,int pitch){return clamp(pitch,1,16384)*c.rate/22050u;}
 void run(Group& g,unsigned base,Sample* bank,unsigned count){
  const bool group=base==2||base==12||base==16;
  if(g.graph.retired()){
   for(unsigned i=0;i<(group?4u:1u);++i)channels[base+i]={};
   return;
  }
  g.graph.effect_tick(g.params,[&](unsigned i,const audio::EngineAudioVoice& v){
   if(i>=(group?4u:1u)||v.sample>count)return 0;
   auto& ch=channels[base+i];int state=v.state;
   bool change=state!=g.state[i]||int(v.sample)!=g.sample[i];
   g.state[i]=state;g.sample[i]=v.sample;
   if(!state||!v.sample)ch={};
   else if(state==1){
    auto& c=bank[v.sample];
    if(c.data.empty()){ch={};return 0;}
    if(change)ch={&c,0,0,0,c.end!=0};
    ch.inc=increment(c,v.pitch_q12);
    ch.gain=clamp<int>(v.gain_q15,0,32767)/(group?2:1);
   }else if(change)ch.loop=false;
   return ch.src?state:0;
  });
 }
 void hit(unsigned sample,int gain,int pitch,uint32_t id=UINT32_MAX){
  if(!sample||sample>42||gain<=0)return;
  unsigned slot=cursor++%4;voiceId[slot]=id;
  auto& c=hits[sample];auto& a=channels[6+slot];
  a={&c,0,increment(c,pitch),clamp(gain,0,27000),false};
 }
 // Original UG shift cue and clutch releases have independent playback state.
 void change(const audio::EngineEnvelopeOutput& cue,unsigned pan,unsigned pov){
  if(!ready)return;
  if(cue.shift_cue==1||cue.shift_cue==2){
   auto& g=shifts[0];g.reset();shifting[0]=true;
   g.params[0]=cue.shift_cue;g.params[1]=cue.shift_gain;
   g.params[3]=pan;g.params[5]=pov==2;
  }
  for(unsigned j=0;j<2;j++)if(cue.disengage&(1u<<j)){
   auto& g=shifts[1+j];g.reset();g.params[1]=20999;shifting[1+j]=true;
  }
  for(unsigned j=0;j<3;j++)if(shifting[j]){
   run(shifts[j],20+j,gears,gearCount);
   if(shifts[j].graph.retired())shifting[j]=false;
  }
 }
 void pavementTick(const RaceSession& s){
  const auto& m=s.telemetry().model;
  const auto& v=s.car().velocity;
  float x=v.x,y=v.y,speed=sqrtf(x*x+y*y);
  float f=m.forward.x,g=m.forward.y;
  int yaw=speed>.1f?int(fabsf(atan2f(f*y-g*x,fabsf(f*x+g*y)))*57.29577637f):0;
  auto value=[](float n){return int(clamp(fabsf(n),0.f,1.f)*1024.f);};
  int xSlip[2]{},ySlip[2]{};
  for(unsigned k=0;k<4;k++){
   const auto& w=m.wheels[k];if(!w.contact)continue;
   xSlip[k/2]=max(xSlip[k/2],value(w.slip_ratio));
   ySlip[k/2]=max(ySlip[k/2],value(w.slip_lateral));
  }
  for(unsigned k=0;k<2;k++){
   auto& g=tyres[k];auto& p=g.params;
   p[3]=xSlip[k];p[4]=ySlip[k];p[5]=ySlip[1-k];
   p[11]=yaw;p[12]=int(clamp(speed*2.237f,0.f,1000.f));
   run(g,12+4*k,pavement,4);
  }
 }
 void tick(const RaceSession& s){
  if(!ready)return;
  trafficTick(s);
  signalChange(s.timing().countdown_shown);
  pavementTick(s);
  auto& h=s.spec();
  float ind=*max_element(h.induction.begin(),h.induction.end());
  if(ind>0){
   audio::TurboSoundInput in;
   in.pressure=s.turbo_pressure()/(ind*4.f);in.rpm=s.car().engine_rpm;
   in.load=s.telemetry().model.throttle*100.f;in.pan=32768;in.balance=512;
   in.release_complete=venting&&vent.graph.retired();
   auto out=control.tick(in,random);
   if(out.start)spool.reset();
   copy(out.spool.begin(),out.spool.end(),spool.params.begin());run(spool,0,turbo,4);
   if(out.blowoff){vent.reset();copy(out.release.begin(),out.release.end(),vent.params.begin());venting=true;}
   if(venting)run(vent,1,turbo,4);
  }
  bool on=s.nitrous().active;
  if(on&&!active){nos.reset();used=true;}
  active=on;nos.params[4]=on?0:1;
  if(used)run(nos,2,gas,3);
  auto& pairs=s.pair_contacts();auto tick=s.timing().step;auto physics=s.telemetry().step;
  unsigned n=0;
  for(size_t i=0;i<pairs.count&&n<48;i++){
   auto& p=pairs.pairs[i];auto& c=p.contact;
   if(pairs.step+1!=tick||p.first||!c.applied||!physics)continue;
   auto& e=events[n++];e={};e.pair=0x80000000u|p.second;e.step=physics;e.other_kind=p.other_kind;
   e.impulse={c.impulse[0],c.impulse[1],c.impulse[2]};e.forward=p.forward;e.up=p.up;
   e.car_subtype=audio::car_collision_subtype(c.position_a,c.position_b,c.velocity_a,c.velocity_b,c.point);
  }
  bool reset=false;
  for(auto& a:s.physics_telemetry()){
   reset|=a.reset!=VehicleTrackReset::none;
   for(size_t j=0;j<a.audio_contact_count&&j<a.audio_contacts.size()&&n<48;j++){
    auto& c=a.audio_contacts[j];events[n++]={a.step,c.polygon,c.impulse,c.forward,c.up,c.slide_mps,3};
   }
  }
  // Age contact episodes even between solver contacts. Once past the
  // scheduler release tail, the next contact can age inactive pairs.
  if(n||reset)grazes=54;
  if(grazes){
   --grazes;
   auto out=collisions.update(tick,physics,events,n,curves,reset);
   if(out.processed){
    for(unsigned i=0;i<2;++i)if(playing[i]!=~0u&&none_of(out.scrapes.begin(),out.scrapes.end(),
         [&](const auto& v){return playing[i]==v.pair;})){
     playing[i]=~0u;channels[10+i]={};
    }
    for(auto& v:out.scrapes){
     unsigned i=playing[0]==v.pair?0:playing[1]==v.pair?1:playing[0]==~0u?0:1;
     if(playing[i]!=~0u&&playing[i]!=v.pair)continue;
     auto& voice=channels[10+i];
     if(playing[i]!=v.pair||v.start)voice={&scrape,0,0,0,true};
     playing[i]=v.pair;voice.inc=increment(scrape,v.pitch_q16>>4);
     voice.gain=min(32767,int(v.gain_q15));
    }
   }
   for(auto& v:out.impacts)if(v.start)hit(v.sample,v.gain_q15,v.pitch_q16>>4);
  }
  if(reset)expireProps();else propTick(s.prop_contacts(),physics);
 }
 template<class Contacts> void propTick(const Contacts& props,uint64_t step){
  if(!step||step<previousPropStep)expireProps();
  if(!step||step==previousPropStep)return;
  previousPropStep=step;
  unsigned admitted=0;
  for(size_t i=0;i<props.count&&i<props.hits.size();i++){
   const auto& p=props.hits[i];const auto& v=p.impulse;
   PropPair* pair=nullptr;
   for(auto& a:propPairs)if(a.id==p.id){pair=&a;break;}
   if(!pair)for(auto& a:propPairs)if(!a.step||step-a.step>=36){pair=&a;break;}
   if(!pair)continue;
   if(!pair->step||step-pair->step>=36){
    *pair={p.id,0,0,1u+unsigned(audio::prop_collision_variant(p.material,counts)),false};
   }
   pair->step=step;
   pair->magnitude=p.magnitude_sum>=0?p.magnitude_sum:pair->magnitude+float(sqrt(v.x*v.x+v.y*v.y+v.z*v.z));
   int level=audio::prop_collision_intensity(pair->magnitude,p.inverse_mass);
   int gain=level>0?curves.impact_gain[level]:0;
   if(!pair->triggered&&gain>0&&admitted<4){
    hit(pair->sample,gain,4096+curves.impact_pitch[level],p.id);
    pair->triggered=true;++admitted;
   }else if(pair->triggered){
    for(unsigned j=0;j<4;++j)if(voiceId[j]==p.id&&channels[6+j].src)
     channels[6+j].gain=clamp(gain,0,27000);
   }
  }
 }
 void render(int* mix,unsigned size){
  for(unsigned j=0;j<std::size(channels);j++){
   auto& ch=channels[j];if(!ch.src)continue;
   auto& sample=*ch.src;unsigned end=ch.loop?sample.end:sample.data.size();
   for(unsigned i=0;i<size;++i){
    if(ch.pos>>12>=end){
     if(!ch.loop){ch={};break;}
     ch.pos=((ch.pos-(end<<12))%((end-sample.begin)<<12))+(sample.begin<<12);
    }
    int v=(sample.data[ch.pos>>12]*ch.gain)>>15;ch.pos+=ch.inc;
    mix[i]+=j==0?v*3:v;
#ifdef FX_CHECK
    int index=j<2?j:j<6?2:j<10?3:j<12?4:j<16?5:j<20?6:7;peak[index]=max(peak[index],abs(v));
#endif
   }
  }
 }
};
}
