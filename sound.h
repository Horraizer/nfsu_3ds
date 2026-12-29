#pragma once
#include "nfsu/engine_audio.h"
#include "engine41.h"
#include "fx.h"
#include "rivals33.h"
namespace square {
namespace au=nfsu::audio;
struct MotorSound {
 Effects fx;
 shared_ptr<au::bmw41::M3EngineAudio> bmw;
 unique_ptr<au::bmw41::Mixer> channels41;
 au::RaceAudioMix gain41;
#ifdef LOOP40
 int peak41=0;
#endif
 RivalAudio rivals;
#ifdef MEASURE
 vector<s16> capture;
#endif
 static constexpr unsigned depth=5,step=384,rate=22050,ring=6144;
 struct Clip {vector<s16> pcm;unsigned start=0,end=0,sourceRate=rate;};
 struct Voice {unsigned id=0,pos=0;int gain=0,pitch=4096;};
 au::EngineAudioGraph graph[2];au::HumanEngineEnvelope env;
 Clip clip[2][4];Voice voice[2][4];
 s16 *buf=nullptr;
 int gainA=0,gainB=0,balance=0,inside=0,channel=-1,peak=0;
 unsigned at=0,blocks=0,underruns=0;u64 base=0,sent=0;
 // A looping DMA channel would eventually replay stale blocks if the
 // game thread stops refilling it. This guard only owns a stop deadline.
 // It never runs a mixer or touches simulation state.
 struct RingGuard {
  u64 deadline=0;
  int channel=-1;
  Thread thread=nullptr;
  std::atomic<bool> quit{false};
  void armLocked(u64 start,u64 samples){
   deadline=start+u64(double(samples)*CSND_TIMER(rate)*SYSCLOCK_ARM11/0x3FEC3FC);
  }
  void checkLocked(u64 now){
   if(deadline&&now>deadline){
    CSND_SetPlayState(channel,0);csndExecCmds(true);deadline=0;
   }
  }
  static void run(void* data){
   auto& self=*static_cast<RingGuard*>(data);
   while(!self.quit.load()){
    svcSleepThread(10000000);
    AudioGuard lock;self.checkLocked(svcGetSystemTick());
   }
  }
  void open(int ch){
   channel=ch;quit=false;
   thread=threadCreate(run,this,16*1024,0x30,-2,false);
  }
  void close(){
   if(!thread)return;
   quit=true;threadJoin(thread,U64_MAX);threadFree(thread);thread=nullptr;
  }
 } guard;
 ndspWaveBuf wave[depth]{};
 bool legacy=false,active=false;
 bool start(Player& music,unsigned tier,int induction,int brand,unsigned traffic,bool useM3)try{
  ifstream f(audioDir+"engine.dat",ios::binary);
  auto read=[&](void*p,size_t n){if(!f.read((char*)p,n))throw runtime_error("engine");};
  unsigned group,upgrade;
  read(&group,4);read(&upgrade,4);
  u8 tuning[100];
  if(useM3){
   bmw=au::bmw41::M3EngineAudio::try_load("romfs:/");
   if(bmw){
    channels41=make_unique<au::bmw41::Mixer>();channels41->set_peak_limiter(true);
    careerTrace("M3 GTR V8 ready");
   }
  }
  if(tier&&audioDir!="romfs:/"){
   if(tier>3)return false;
   ifstream params(audioDir+"tune"+to_string(tier)+".dat",ios::binary);
   if(!params.read((char*)tuning,100))return false;
   upgrade=tier;
   if(!bmw)f=ifstream("romfs:/pair"+to_string(group)+"u"+to_string(upgrade)+".dat",ios::binary);
   if(!f)return false;
  }else read(tuning,100);
  careerTrace("engine sound group=%u level=%u",group,upgrade);
  auto level=[&](unsigned i){return s16(tuning[i]|(tuning[i+1]<<8));};
  gainA=level(10);gainB=level(12);balance=level(60);inside=level(62);
  env.configure(au::engine_envelope_tuning(tuning,100));
  if(!bmw)for(int bank=0;bank<2;++bank){
   unsigned n;read(&n,4);if(!n||n>1024*1024)return false;
   vector<uint8_t> b(n);read(b.data(),n);
   graph[bank].load(b,group,upgrade);
   for(const auto& s:au::parse_abk(b).samples){
    if(s.index<1||s.index>4||!au::engine_sample_rate(s.rate,false)||s.channels!=1||s.frames>250000)return false;
    auto& c=clip[bank][s.index-1];c.sourceRate=s.rate;c.pcm.resize(s.frames);size_t off=0;
    au::decode_bank_sample(b,s,[&](const uint8_t*p,size_t bytes){
     if(bytes%2||off+bytes/2>c.pcm.size())throw runtime_error("pcm");
     memcpy(c.pcm.data()+off,p,bytes);off+=bytes/2;
    });
    c.start=s.loop_start;c.end=s.loop_end?s.loop_end:off;
    if(off!=s.frames||c.start>=c.end||c.end>off)return false;
   }
   for(auto& c:clip[bank])if(!c.end)return false;
  }
  fx.load("romfs:/racefx.bin",max(tier,upgrade),"romfs:/",playerName,clamp(induction,0,3),brand,traffic);
  legacy=music.legacy;
  if(legacy){
   for(int i=0;i<32;i++)if((csndChannels&(1u<<i))&&i!=music.channels[0]&&i!=music.channels[1]){channel=i;break;}
   if(channel<0)return false;
  }else{
   channel=1;ndspChnReset(channel);ndspChnSetRate(channel,rate);
   ndspChnSetFormat(channel,NDSP_FORMAT_MONO_PCM16);ndspChnSetInterp(channel,NDSP_INTERP_LINEAR);
   float mix[12]={.78f,.78f};ndspChnSetMix(channel,mix);
  }
  buf=(s16*)linearAlloc(ring*2);
  if(buf&&legacy)guard.open(channel);
  return buf!=nullptr;
 }catch(...){return false;}
 int volume=8;
 void render(s16* out,const Drive& engine){
  auto& s=*engine.session;auto& car=s.car();auto& h=s.spec().handling;auto& t=s.telemetry().model;
  au::EngineEnvelopeInput in;
  in.rpm=car.engine_rpm;in.maximum_rpm=h.max_rpm;
  in.drive_load=t.audio_transmitted_torque;in.load_divisor=0;
  for(float v:h.torque)in.load_divisor=max(v,in.load_divisor);
  in.throttle=t.throttle;in.brake=t.brake;in.handbrake=t.handbrake;
  in.gear=car.gear;in.gear_ratio=h.gear_ratios.at(clamp(in.gear,0,int(nfsu::kVehicleGearSlots)-1));
  in.first_gear_ratio=h.gear_ratios[2];in.game_state=int(s.timing().stage);in.dt=step/float(rate);
  auto ctl=env.tick(in);
  auto eye=s.camera().eye;auto p=pose(car);unsigned pov=unsigned(s.camera().pov);
  auto pan=au::human_engine_camera_balance({float(car.position.x),float(car.position.y),float(car.position.z)},
    {p.fx,p.fy,0},{float(eye.x),float(eye.y),float(eye.z)},balance,inside,1,pov);
  auto g=au::human_engine_audio_gains(gainA,gainB,int(pan.phase),ctl.gain_boost,ctl.adaptive_blend,
    ctl.adaptive_offset,ctl.adaptive_balance_boost,pov);
  int mix[step]={};
  if(bmw){
   au::bmw41::RaceAudioSnapshot input{float(car.engine_rpm),float(car.owner_speeds.magnitude),
     float(t.throttle),int(car.gear),car.engine.cutoff_until>0.F};
   gain41.begin_frame(s.nitrous().active,step/float(rate));
   bmw->update(input,*channels41,gain41.human_engine(),gain41.shift(),pan.angle);
   const auto control=env.profile_state();
   gain41.human(control.time,input.speed_mps,control.throttle_on,control.throttle_off,control.last_shift,
                control.audible_rpm,control.gear,s.timing().race_ticks,s.crash_camera_event()==6||s.crash_camera_event()==7);
   s16 stereo[step*2];
   channels41->render(stereo,step);
   for(unsigned i=0;i<step;++i){
    mix[i]=(int(stereo[i*2])+int(stereo[i*2+1]))/2;
#ifdef LOOP40
    peak41=max(peak41,abs(mix[i]));
#endif
   }
  }else fx.change(ctl,pan.angle,pov);
  if(!bmw)for(unsigned k=0;k<2;k++){
   auto signals=graph[k].tick(ctl.rpm,ctl.load,step*1000.f/rate,g[0],g[1],pan.angle);
   for(unsigned j=0;j<4;++j){
    auto& v=voice[k][j];auto& sig=signals[j];
    bool play=sig.state==1&&sig.sample&&sig.sample<=4;
    if(!play&&!v.gain)continue;
    bool retrigger=play&&v.id!=sig.sample;
    if(retrigger){v.pos=0;v.id=sig.sample;v.gain=0;}
    if(!v.id)continue;
    auto& c=clip[k][v.id-1];int target=play?clamp<int>(sig.gain_q15,0,32767):0;
    // Q12 pitch * rate + rounding stays below 2^30 even at 48155 Hz.
    int pitch=int((clamp<int>(sig.pitch_q12,128,16384)*c.sourceRate+rate/2)/rate);
    if(retrigger)v.pitch=pitch;
    int g0=v.gain*256,p0=v.pitch*256,dg=(target-v.gain)*256/int(step),dp=(pitch-v.pitch)*256/int(step);
    for(unsigned i=0;i<step;i++){
     unsigned a=v.pos>>12,b=a+1<c.end?a+1:c.start;
     int value=c.pcm[a]+(((c.pcm[b]-c.pcm[a])*int(v.pos&4095))>>12);
     mix[i]+=(value*(g0>>8))>>15;
     g0+=dg;p0+=dp;v.pos+=p0>>8;
     while((v.pos>>12)>=c.end)v.pos-=(c.end-c.start)<<12;
    }
    v.gain=target;v.pitch=pitch;if(!play)v.id=0;
   }
  }
  rivals.render(mix,step);
  fx.render(mix,step);
  for(unsigned j=0;j<step;j++){
   int a=mix[j]*volume/22;peak=max(peak,abs(a));out[j]=s16(clamp(a,-32767,32767));
  }
#ifdef MEASURE
  if(blocks<800)capture.insert(capture.end(),out,out+step);
#endif
  ++blocks;
 }
 void stopPlayback(){
  // A throw during priming can leave NDSP reading the first queued block
  // before update marks the whole batch active.
  if(legacy){
   if(active){AudioGuard lock;guard.deadline=0;CSND_SetPlayState(channel,0);csndExecCmds(true);}
  }else if(buf)ndspChnWaveBufClear(channel);
  active=false;
 }
 void mute(){
  if(!active)return;
  stopPlayback();sent=0;at=0;env.reset();fx.reset();rivals.reset();
  if(bmw){
   bmw->reset(*channels41);gain41=au::RaceAudioMix{};
   for(unsigned i=0;i<au::bmw41::kMixVoices;++i)channels41->stop(i);
  }
  for(auto& b:voice)for(auto& v:b)v={};
 }
 void update(const Drive& e,bool go){
  if(!buf)return;
  if(!go){mute();return;}
  // Keep enough audio through a slow rendered frame, without carrying
  // five old blocks of RPM into the next throttle change.
  const unsigned lead=e.drift()?3:4;
  if(!legacy){
   unsigned queued=0;
   for(auto& w:wave){
    auto status=static_cast<volatile ndspWaveBuf&>(w).status;
    queued+=status==NDSP_WBUF_QUEUED||status==NDSP_WBUF_PLAYING;
   }
   if(active&&!queued)++underruns;
   for(unsigned i=queued;i<lead;i++){
    auto& w=wave[at];auto st=static_cast<volatile ndspWaveBuf&>(w).status;
    if(st==NDSP_WBUF_QUEUED||st==NDSP_WBUF_PLAYING)break;
    auto b=buf+at*step;render(b,e);DSP_FlushDataCache(b,step*2);
    w={};w.data_vaddr=b;w.nsamples=step;ndspChnWaveBufAdd(channel,&w);at=(at+1)%depth;
   }
   active=true;return;
  }
  auto pos=active?u64(double(svcGetSystemTick()-base)*(double(0x3FEC3FC)/CSND_TIMER(rate)/double(SYSCLOCK_ARM11))):0;
  if(active){
   AudioGuard lock;
   if(pos>sent||!guard.deadline){
    ++underruns;guard.deadline=0;
   // Re-prime the DMA ring without discarding current impacts or engine envelopes.
    CSND_SetPlayState(channel,0);csndExecCmds(true);
    active=false;sent=pos=0;
   }
  }
  if(!active){memset(buf,0,ring*2);GSPGPU_FlushDataCache(buf,2*ring);}
  while(sent<pos+lead*step){
   // Always leave several silent blocks immediately beyond the live
   // frontier, even if the guard is late or could not be created.
   static_assert(ring>=16*step && ring%step==0);
   auto quiet=buf+((sent+8*step)%ring);
   memset(quiet,0,step*2);GSPGPU_FlushDataCache(quiet,step*2);
   auto b=buf+(sent%ring);render(b,e);GSPGPU_FlushDataCache(b,step*2);sent+=step;
  }
  AudioGuard lock;
  if(!active){
   base=svcGetSystemTick();active=csndPlaySound(channel,SOUND_REPEAT|SOUND_FORMAT_16BIT|SOUND_LINEAR_INTERP,
    rate,.78f,0,buf,buf,ring*2)==0;
   if(!active)sent=0;
  }else if(!guard.deadline){
   // The old queue expired during rendering. Re-prime on the next tick.
   ++underruns;active=false;sent=0;
  }
  if(active)guard.armLocked(base,sent);
 }
 void stop(){stopPlayback();guard.close();
#ifdef MEASURE
  if(auto f=fopen("sdmc:/ui-engine.pcm","wb")){fwrite(capture.data(),2,capture.size(),f);fclose(f);}
#endif
  if(buf)linearFree(buf);
  buf=nullptr;}
};
}
static square::MotorSound motor;
