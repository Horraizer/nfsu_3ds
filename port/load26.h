#pragma once
#include "nfsu/frontend.h"
#include "nfsu/race_feng_clock.h"
#include <memory>
#include <atomic>
#include <new>
#include <cmath>
#include <cstdio>
#include <cstring>
extern void careerTrace(const char*,...);

// Native BGR8, rotated once by the host using the retail software renderer.
// During a load this owns the display after the previous presenter is fenced.
// The game never allocates or uploads a loading atlas to PICA.
namespace load26 {
inline nfsu::RaceLoadingTips tips;
inline bool live(){return aptIsActive()&&!aptShouldClose()&&gspHasGpuRight();}
inline bool read(const char* path,void* dst,size_t n){
 FILE* f=std::fopen(path,"rb");
 if(!f)return false;
 bool ok=std::fread(dst,1,n,f)==n&&std::fgetc(f)==EOF&&!std::ferror(f);
 std::fclose(f);return ok;
}
struct Page {
 static constexpr unsigned image=400*240*3,step=92*8*3,bar=16+step*61;
 std::unique_ptr<u8[]> pixels,tiles;
 u64 start=0;
 int last=-1;
 unsigned shown=0;
 bool active()const{return bool(pixels);}
 Thread worker=nullptr;
 std::atomic<bool> stop{false};
 static void animate(void* arg){
  auto& p=*static_cast<Page*>(arg);
  while(!p.stop.load(std::memory_order_acquire)){
   // Never consume the presentation event or block the main APT loop.
   if(live()&&!gspIsPresentPending(GFX_TOP)&&!gspIsPresentPending(GFX_BOTTOM))
    p.render(double(svcGetSystemTick()-p.start)/SYSCLOCK_ARM11,true);
   svcSleepThread(6000000);
  }
 }
 void run(){
  if(worker||!active()||!tiles)return;
  stop.store(false,std::memory_order_release);
  s32 priority=0x30;svcGetThreadPriority(&priority,CUR_THREAD_HANDLE);
  worker=threadCreate(animate,this,48*1024,priority,2,false);
  if(!worker)worker=threadCreate(animate,this,48*1024,priority,-2,false);
 }
 void close(){
  if(worker){
   stop.store(true,std::memory_order_release);
   threadJoin(worker,U64_MAX);threadFree(worker);worker=nullptr;
  }
  if(shown&&live()&&gspIsPresentPending(GFX_TOP))gspWaitForVBlank();
  if(shown)careerTrace("loading end displays=%u",shown);
  pixels.reset();tiles.reset();last=-1;shown=0;start=0;
 }
 bool render(double seconds,bool background=false){
  if(!active()||!live())return false;
  float x=nfsu::RaceLoadingArt::indicator_x(seconds);
  int m=int(std::lround((x+37.f)*(20.f/37.f)));
  if(!tiles||m<0||m>60)m=0;
  if(last==m)return true;
  if(gspIsPresentPending(GFX_TOP)||gspIsPresentPending(GFX_BOTTOM)){
   if(background)return true;
   gspWaitForVBlank();
  }
  if(!live()||gfxGetScreenFormat(GFX_TOP)!=GSP_BGR8_OES||gfxGetScreenFormat(GFX_BOTTOM)!=GSP_BGR8_OES)return false;
  u8* top=gfxGetFramebuffer(GFX_TOP,GFX_LEFT,nullptr,nullptr);
  if(!top)return false;
  std::memcpy(top,pixels.get(),image);
  if(m)for(int col=0;col<92;++col)
    std::memcpy(top+3*((157+col)*240+180),tiles.get()+16+m*step+col*24,24);
  if(R_FAILED(GSPGPU_FlushDataCache(top,image)))return false;
  if(!background&&!shown){
   auto* back=gfxGetFramebuffer(GFX_BOTTOM,GFX_LEFT,nullptr,nullptr);
   if(!back)return false;
   std::memset(back,0,320*240*3);
   if(R_FAILED(GSPGPU_FlushDataCache(back,320*240*3)))return false;
   gfxScreenSwapBuffers(GFX_BOTTOM,false);
  }
  if(!live()||(background&&(stop.load(std::memory_order_acquire)||gspIsPresentPending(GFX_TOP))))return false;
  gfxScreenSwapBuffers(GFX_TOP,false);
  if(!background&&!shown)gspWaitForVBlank();
  last=m;++shown;
  return true;
 }
 bool open(const char* reason,unsigned tip){
  close();
  if(!live())return false;
  pixels.reset(new(std::nothrow) u8[image]);
  if(!pixels)return false;
  char path[64];std::snprintf(path,sizeof path,"romfs:/loading/page%u.bgr",tip);
  if(!read(path,pixels.get(),image)){
   if(!tip||!read("romfs:/loading/page0.bgr",pixels.get(),image)){close();return false;}
   tip=0;
  }
  tiles.reset(new(std::nothrow) u8[bar]);
  const unsigned bounds[]={157,249,180,188};
  if(tiles&&(!read("romfs:/loading/motion.bin",tiles.get(),bar)||std::memcmp(tiles.get(),bounds,16)))tiles.reset();
  start=svcGetSystemTick();
  if(!render(0)){close();return false;}
  tips.shown(tip);
  careerTrace("loading begin %s tip=%u animated=%u",reason,tip,unsigned(bool(tiles)));
  return true;
 }
 void pulse(){
  if(!worker&&active())render(double(svcGetSystemTick()-start)/SYSCLOCK_ARM11);
 }
};
inline Page page;
struct Close {~Close(){page.close();}};
inline u64 ns(){u64 t=svcGetSystemTick();return t/SYSCLOCK_ARM11*1000000000ULL+(t%SYSCLOCK_ARM11)*1000000000ULL/SYSCLOCK_ARM11;}
inline bool finish(){
 if(!page.active())return live();
 nfsu::RaceFengClock producer;
 nfsu::RaceFinishLoadingClock clock(producer,ns());
 do{
  if(!aptMainLoop()||!live())return false;
  gspWaitForVBlank();
  clock.sample(ns());
  if(!page.render(clock.original_ticks()/4000.))return false;
 }while(!nfsu::race_finish_loading_ready(clock.original_ticks(),true));
 careerTrace("loading finish ticks=%u",unsigned(clock.original_ticks()));
 return true;
}
}
