// 3DS implementation of the shared movie mixer's 48 kHz stereo contract.
#include <3ds.h>
#include "../apt46.h"
#include "nfsu/audio_output.h"
#include <algorithm>
#include <atomic>
#include <array>
#include <cstring>
#include <cstdio>
#include <exception>
#include <stdexcept>
extern "C" void trace_pcm(const char*,unsigned,unsigned,unsigned);
namespace nfsu::audio {
struct Output::Impl {
 static constexpr unsigned block=2048, slots=12, ring=32768;
 Render render;
 std::atomic<bool> quit{false},broken{false};
 std::atomic<unsigned> head{0},position{0},queued{0},miss{0};
 bool dsp=false,cs=false,started=false;
 int ids[2]{-1,-1};
 s16* memory=nullptr;
 Thread worker=nullptr;
 life46::Hook hook;
 life46::Suspension suspended;
 LightLock lock{};
 struct Guard {
  LightLock& lock;
  explicit Guard(LightLock& l):lock(l){LightLock_Lock(&lock);}
  ~Guard(){LightLock_Unlock(&lock);}
 };
 Impl(){LightLock_Init(&lock);}
 // first is the absolute media position of sample zero of the current ring.
 u64 origin=0;
 unsigned written=0,first=0;
 unsigned peak=0;
 ndspWaveBuf wave[slots]{};
 static void entry(void* p){
  auto& self=*static_cast<Impl*>(p);
  try {self.loop();}catch(...){self.broken=true;}
  Guard guard(self.lock);
  if(self.cs&&self.started)self.stopRing();
 }
 void produce(s16* data){
   render(data,block);
   for(unsigned i=0;i<block*2;i++){data[i]=int(data[i])*7/10;peak=std::max(peak,unsigned(std::abs(int(data[i]))));}
 }
 void stopRing(){
  for(auto id:ids)CSND_SetPlayState(id,0);
  csndExecCmds(true);started=false;
 }
 void updateRing(bool suspend){
  if(!started)return;
  const auto elapsed=svcGetSystemTick()-origin;
  const double played=double(elapsed)/SYSCLOCK_ARM11*(double(0x3FEC3FC)/CSND_TIMER(48000));
  const unsigned available=written-first;
  const bool late=played>=double(available)+1;
  const unsigned consumed=late?available:unsigned(played);
  head=first+consumed;
  if(!late&&!suspend)return;
  if(late)++miss;
  stopRing();
  // Looping channels restart at physical offset zero. Move the unread
  // samples there, including a wrapped suffix, without advancing the decoder.
  const unsigned keep=available-consumed;
  for(unsigned side=0;side<2;++side){
   auto* p=memory+side*ring;
   if(keep)std::rotate(p,p+(consumed%ring),p+ring);
   std::fill(p+keep,p+ring,0);
   GSPGPU_FlushDataCache(p,ring*2);
  }
  first=head.load();queued=keep;
 }
 void startRing(){
  if(started||written-first<8*block)return;
  origin=svcGetSystemTick();
  started=true;
  for(int side=0;side<2;side++){
   auto* ptr=memory+side*ring;
   if(csndPlaySound(ids[side],SOUND_REPEAT|SOUND_FORMAT_16BIT|SOUND_LINEAR_INTERP,48000,
        .76f,side?1.f:-1.f,ptr,ptr,ring*2)!=0){
    stopRing();broken=true;return;
   }
  }
 }
 static void lifecycle(APT_HookType event,void* arg){
  auto& s=*static_cast<Impl*>(arg);
  Guard guard(s.lock);
  if(event==APTHOOK_ONEXIT){s.quit=true;return;}
  if(s.quit||!s.suspended.change(event))return;
  if(s.dsp)ndspChnSetPaused(0,s.suspended.paused()||!s.started);
  else if(s.suspended.paused())s.updateRing(true);
  // Restart on the producer thread after restore. A pending decoder
  // block can then publish against the new first position.
 }
 bool needBlock(){
  Guard guard(lock);
  if(quit||suspended.paused())return false;
  if(!dsp){
   startRing();
   if(broken)return false;
   updateRing(false);
   queued=written-head.load();
   return queued.load()<=ring-2*block;
  }
  unsigned played=head.load();
  for(unsigned i=0;i<slots&&played<written;i++){
   unsigned slot=(played/block)%slots;
   const auto state=static_cast<volatile ndspWaveBuf&>(wave[slot]).status;
   if(state!=NDSP_WBUF_DONE)break;
   played+=block;
  }
  if(started&&played==written&&played>head.load())++miss;
  head=played;
  unsigned now=played;
  if(played<written){
   const auto& w=wave[(played/block)%slots];
   const u16 before=ndspChnGetWaveBufSeq(0);
   const unsigned pos=ndspChnGetSamplePos(0);
   if(before==w.sequence_id&&before==ndspChnGetWaveBufSeq(0)&&pos<block)now+=pos;
  }
  position=std::max(position.load(),now);
  queued=written-played;
  return written-played<(slots-1)*block;
 }
 bool publish(s16* pcm){
  Guard guard(lock);
  if(quit||suspended.paused())return false;
  if(dsp){
   DSP_FlushDataCache(pcm,block*4);
   auto& w=wave[(written/block)%slots];w={};w.data_vaddr=pcm;w.nsamples=block;
   ndspChnWaveBufAdd(0,&w);
   written+=block;
   if(!started&&written>=4*block){ndspChnSetPaused(0,false);started=true;}
  }else{
   // Decode can stall on SD. Account for elapsed playback before reusing
   // memory, even when HOME arrived in the middle of a block.
   updateRing(false);
   const unsigned offset=(written-first)%ring;
   const unsigned n=std::min(block,ring-offset);
   for(unsigned side=0;side<2;++side){
    auto* p=memory+side*ring;
    for(unsigned i=0;i<n;i++)p[offset+i]=pcm[2*i+side];
    GSPGPU_FlushDataCache(p+offset,n*2);
    if(n<block){
     for(unsigned i=n;i<block;i++)p[i-n]=pcm[2*i+side];
     GSPGPU_FlushDataCache(p,(block-n)*2);
    }
   }
   written+=block;startRing();
  }
  queued=written-head.load();
  return true;
 }
 void loop(){
  std::array<s16,block*2> chunk;
  while(!quit&&!broken){
   if(!needBlock()){svcSleepThread(2000000);continue;}
   auto* pcm=dsp?memory+((written/block)%slots)*block*2:chunk.data();
   // APT must never wait for file I/O. Only this producer advances written.
   produce(pcm);
   while(!quit&&!broken&&!publish(pcm))svcSleepThread(2000000);
  }
 }
 ~Impl(){
  hook.reset();quit=true;
  if(worker){threadJoin(worker,U64_MAX);threadFree(worker);trace_pcm(dsp?"ndsp":"csnd",head.load(),peak,miss.load());}
  if(dsp){ndspChnWaveBufClear(0);ndspChnReset(0);ndspExit();}
  if(cs){
   if(started)stopRing();
   csndExit();
  }
  if(memory)linearFree(memory);
 }
};
Output::Output()=default;
Output::~Output(){stop();}
void Output::stop(){impl_.reset();}
bool Output::start(Render render,std::string& error){
 stop();
 auto s=std::make_unique<Impl>();s->render=std::move(render);error.clear();
 if(R_SUCCEEDED(ndspInit())){
  s->dsp=true;ndspSetOutputMode(NDSP_OUTPUT_STEREO);ndspChnReset(0);
  ndspChnSetFormat(0,NDSP_FORMAT_STEREO_PCM16);ndspChnSetRate(0,48000);
  ndspChnSetInterp(0,NDSP_INTERP_POLYPHASE);ndspChnSetPaused(0,true);
  float mix[12]={1.f,1.f};ndspChnSetMix(0,mix);
 }else{
  if(csndInit()!=0){error="No 3DS audio device";return false;}
  s->cs=true;int n=0;
  for(int i=0;i<32&&n<2;i++)if(csndChannels&(1u<<i))s->ids[n++]=i;
  if(n!=2){error="No stereo CSND pair";return false;}
 }
 s->memory=static_cast<s16*>(linearAlloc(4*Impl::ring));
 if(!s->memory){error="Movie PCM allocation";return false;}
 std::memset(s->memory,0,4*Impl::ring);
 s32 pri=0x30;svcGetThreadPriority(&pri,CUR_THREAD_HANDLE);
 int priority=std::clamp<int>(pri-1,0x19,0x30);
 u32 share=0;
 if((R_SUCCEEDED(APT_GetAppCpuTimeLimit(&share))&&share>=30)||R_SUCCEEDED(APT_SetAppCpuTimeLimit(30)))
  s->worker=threadCreate(Impl::entry,s.get(),192*1024,priority,1,false);
 if(!s->worker)s->worker=threadCreate(Impl::entry,s.get(),192*1024,priority,-2,false);
 if(!s->worker){error="Movie worker";return false;}
 s->hook.attach(Impl::lifecycle,s.get());
 impl_=std::move(s);
 return true;
}
std::string Output::error()const{
 if(!impl_||!impl_->broken)return {};
 return "Movie PCM failed";
}
Output::Stats Output::stats()const noexcept{
 Stats s{};if(impl_){s.played_frames=impl_->dsp?impl_->position.load():impl_->head.load();s.queued_frames=impl_->queued.load();s.late=impl_->miss.load();}
 return s;
}
}
