// New 3DS application entry point.
#include <3ds.h>
#include <citro2d.h>
#include "gpu_program42.h"
#include "apt46.h"
#include "pica46.h"
#include "mount50.h"
#include <algorithm>
#include "player.h"
#include "songs.h"
#include "nfsu/frontend.h"
#include "load26.h"
#include "quick40.h"
#include "nfsu/intro_movie.h"
#include "nfsu/career_profiles.h"
#include "profile44.h"
#include <array>
#include <cstdarg>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <optional>
#include <vector>
extern "C" {unsigned int __stacksize__=1024*1024;}
// Keep the SDK defaults under small homebrew slots. On an expanded slot,
 // use otherwise idle general RAM for the largest contiguous road buffers.
extern "C" void __real___system_allocateHeaps(void);
#include <malloc.h>
extern "C" u32 __ctru_heap_size;
extern "C" u32 __ctru_linear_heap_size;
extern "C" void __wrap___system_allocateHeaps(void){
 Handle limit=0;
 if(R_SUCCEEDED(svcGetResourceLimit(&limit,CUR_PROCESS_HANDLE))){
  ResourceLimitType key=RESLIMIT_COMMIT;s64 maxBytes=0,usedBytes=0;
  if(R_SUCCEEDED(svcGetResourceLimitLimitValues(&maxBytes,limit,&key,1))&&
     R_SUCCEEDED(svcGetResourceLimitCurrentValues(&usedBytes,limit,&key,1))&&
     maxBytes-usedBytes>=84LL*1024*1024)__ctru_linear_heap_size=(maxBytes-usedBytes>=94LL*1024*1024?50:44)*1024*1024;
  svcCloseHandle(limit);
 }
 __real___system_allocateHeaps();
}
int enterCareer(nfsu::CareerCatalog&&,nfsu::CareerProfile&&,const std::filesystem::path&);
namespace {
using namespace nfsu;
const std::string root="sdmc:/3ds/UGData";
constexpr unsigned W=400,H=240;
static std::array<unsigned char,W*H*4> rgba;
static std::string page;
static unsigned frames,visits,calls;
static bool interrupted=false;
FILE* journal=nullptr;
void logline(const char* fmt,...){
 if(!journal)return;
 std::fprintf(journal,"%lu ",static_cast<unsigned long>(osGetTime()%10000000));
 va_list args;va_start(args,fmt);std::vfprintf(journal,fmt,args);va_end(args);
 std::fputc('\n',journal);std::fflush(journal);
}
void event(const char* name){logline("%s",name);}
void enter(const char* name){
 page=name;frames=calls=0;
 if(page=="welcome")++visits;
 logline("page %s visit=%u linear=%u",name,visits,unsigned(linearSpaceFree()));
}
struct Cancel{};
struct Soundtrack {
 square::Player stream;
 life46::Hook events;
 life46::Suspension suspended;
 bool started=false;
 static void lifecycle(APT_HookType event,void* arg){
  auto& self=*static_cast<Soundtrack*>(arg);
  if(event==APTHOOK_ONEXIT){self.stream.quit=true;return;}
  if(self.suspended.change(event))self.stream.pause(self.suspended.paused());
 }
 void begin(){
  stream.requested=playlist40.menu;
  started=stream.start();
  if(started)events.attach(lifecycle,this);
  logline("music ready=%u device=%s",unsigned(started),stream.legacy?"csnd":"ndsp");
 }
 int current()const{return stream.playing.load();}
 void end(){
  if(!started)return;
  events.reset();
  playlist40.choose(stream.requested,false);stream.stop();started=false;
  logline("music stop song=%d blocks=%d misses=%d",current(),stream.submitted.load(),stream.underruns.load());
 }
 ~Soundtrack(){end();}
};
void require(bool ok,const std::string& error){if(!ok)throw std::runtime_error(error.empty()?"operation failed":error);}
void life(APT_HookType hook,void*){
 // Only an actual application exit cancels the outer UI loop.
 if(hook==APTHOOK_ONEXIT)interrupted=true;

}
bool appletMainLoop(){if(!aptMainLoop()||interrupted)throw Cancel{};return true;}
constexpr int AppletFocusState_InFocus=1;
int appletGetFocusState(){return aptIsActive()?AppletFocusState_InFocus:0;}
u64 armGetSystemTick(){return svcGetSystemTick();}
u64 armTicksToNs(u64 n){return (n/SYSCLOCK_ARM11)*1000000000ULL+(n%SYSCLOCK_ARM11)*1000000000ULL/SYSCLOCK_ARM11;}
constexpr u32 HidNpadButton_Plus=KEY_START,HidNpadButton_A=KEY_A,HidNpadButton_B=KEY_B,HidNpadButton_X=KEY_X,
 HidNpadButton_Left=KEY_DLEFT,HidNpadButton_Right=KEY_DRIGHT,HidNpadButton_Up=KEY_DUP,HidNpadButton_Down=KEY_DDOWN,
 HidNpadButton_StickLUp=KEY_CPAD_UP,HidNpadButton_StickLDown=KEY_CPAD_DOWN;
struct ButtonState{u32 down=0;int x=0,y=0;};
void padUpdate(ButtonState* p){
 hidScanInput();circlePosition c{};hidCircleRead(&c);
 *p={hidKeysDown(),c.dx*200,c.dy*200};++calls;
#ifdef SCRIPT
 p->x=p->y=0;p->down=0;
 if(page=="title"&&frames>=36){
#ifdef THROUGH
  static unsigned splash=0;
  p->down=KEY_A;
  if(++splash==2)event("splash again");
#else
  p->down=KEY_A;
#endif
 }
 if(page=="profile"&&frames>=30){
#ifdef THROUGH
  static bool canceled=false;
  p->down=canceled?KEY_A:KEY_B;canceled=true;
#else
  p->down=KEY_A;
#endif
 }
#ifdef LOOP40
 static int iteration=-1;
 if(page=="main"){
  if(frames==12){p->down=KEY_DDOWN;++iteration;}
  if(frames==30)p->down=KEY_A;
 }
 if(page=="quick"){
  if(!iteration){
   if(frames==12||frames==15)p->down=KEY_DDOWN;
   if(frames==18)p->down=KEY_DLEFT;
  }
  if(frames==14&&iteration>1)p->down=KEY_DRIGHT;
  if(frames==33)p->down=iteration?KEY_A:KEY_X;
 }
#elif defined(HUB_TEST40)
 static unsigned menus40=0;
 if(page=="main"){
  if(frames==12)p->down=menus40?KEY_DUP:KEY_DDOWN;
  if(frames==30)p->down=KEY_A;
 }
 if(page=="quick"){
  if(frames==12||frames==15)p->down=KEY_DUP;
  if(frames==18)p->down=KEY_DRIGHT;
  if(frames==25){
   if(++menus40!=1)throw std::runtime_error("wrong main menu after cancel");
   p->down=KEY_B;
  }
 }
#elif defined(PLUS41)
 if(page=="main"&&frames==30)p->down=KEY_A;
#elif defined(QUICK_TEST40)||defined(CUSTOM_TEST40)
 if(page=="main"){
  if(frames==12)p->down=KEY_DDOWN;
#ifdef CUSTOM_TEST40
  if(frames==14||frames==16)p->down=KEY_DDOWN;
#endif
  if(frames==30)p->down=KEY_A;
 }
 if(page=="quick"||page=="custom"){
  if(frames==20)p->down=KEY_DRIGHT;
  if(frames==33)p->down=KEY_A;
 }
#elif defined(PAGES_TEST33)
 static unsigned panels=0;
 if(page=="main"){
  if((!panels&&frames==15)||frames==18||(panels&&frames==22))p->down=KEY_DDOWN;
  if(frames==31)p->down=KEY_A;
 }
 if(page=="statistics"||page=="settings"){
  if(frames==16)p->down=KEY_DRIGHT;
  if(frames==34){p->down=KEY_B;++panels;}
 }
#else
 if(page=="main"&&frames>=45)p->down=KEY_A;
#endif
 if(page=="welcome"&&frames>=38){
#ifdef THROUGH
  static bool declined=false;p->down=declined?KEY_A:KEY_B;declined=true;
#else
  p->down=KEY_A;
#endif
 }
#if !defined(MOVIES) && !defined(THROUGH)
 if((page=="boot"||page=="day"||page=="02_FAN_s"||page=="02_FAN_e")&&frames>=24)p->down=KEY_A;
#endif
 if(calls>200000)throw std::runtime_error("input timeout");
#endif
}
u32 padGetButtonsDown(ButtonState* p){return p->down;}
ButtonState padGetStickPos(ButtonState* p,int){return *p;}
ScreenImage surface(){return {rgba.data(),W,H,W*4};}
[[maybe_unused]] void capture(u8* pixels){
 (void)pixels;
#ifdef SCRIPT
 if(frames==8||frames==18||(frames==76&&page=="title")||frames==26){
  char path[128];std::snprintf(path,sizeof(path),"sdmc:/ug-%s-%u-%u.bgr",page.c_str(),visits,frames);
  FILE* f=std::fopen(path,"wb");
  if(f){std::fwrite(pixels,1,W*H*3,f);std::fclose(f);}
 }
#endif
}
#include "ui_gpu.h"
void leaveProfileDisplay(){
 if(!life46::live())throw Cancel{};
 require(life46::fence(),"Profile display fence");
 if(!life46::waitDisplay(GFX_TOP))throw Cancel{};
}
void swap(u8* pixels,bool wait=true){
 ++frames;capture(pixels);
 GSPGPU_FlushDataCache(pixels,W*H*3);gfxScreenSwapBuffers(GFX_TOP,false);if(wait)gspWaitForVBlank();
}
void present_ui(){
 if(!life46::waitDisplay(GFX_TOP))throw Cancel{};
 auto* dst=gfxGetFramebuffer(GFX_TOP,GFX_LEFT,nullptr,nullptr);
 require(dst!=nullptr,"Title display");
 for(unsigned x=0;x<W;x++)for(unsigned y=0;y<H;y++){
  auto* d=dst+3*(x*H+H-1-y);auto* s=rgba.data()+4*(y*W+x);
  d[0]=s[2];d[1]=s[1];d[2]=s[0];
 }
 swap(dst);
}
static unsigned clip=0;static uint64_t stamp=0;
void present(const MovieFrame& f){
 const unsigned w=f.width,h=f.height,n=w*h;
 require(w&&h&&w<=1024&&h<=1024&&f.yuv.size()==n*3/2,"video plane size");
 if(!frames||stamp>f.timestamp_units){++clip;logline("picture %ux%u display=%ux%u clip=%u before=%u",w,h,f.display_width,f.display_height,clip,frames);}
 stamp=f.timestamp_units;
 const unsigned dw=f.display_width?f.display_width:w,dh=f.display_height?f.display_height:h;
 const unsigned sx=std::min(W,H*dw/dh),sy=std::min(H,W*dh/dw);
 require(sx&&sy,"video aspect");
 if(!life46::waitDisplay(GFX_TOP))throw Cancel{};
 auto* dst=gfxGetFramebuffer(GFX_TOP,GFX_LEFT,nullptr,nullptr);
 require(dst!=nullptr,"Movie display");
 if(sy!=H)std::memset(dst,0,W*H*3);
 else if(sx<W){std::memset(dst,0,3*H*((W-sx)/2));std::memset(dst+3*H*(sx+(W-sx)/2),0,3*H*((W-sx+1)/2));}
 unsigned rows[H],chroma[H];
 for(unsigned i=0;i<sy;++i){
  const auto row=((2*i+1)*h/(2*sy));rows[i]=row*w;chroma[i]=n+row/2*(w/2);
 }
 for(unsigned x=0;x<sx;++x){
  const auto u=(2*x+1)*w/(2*sx);
  for(unsigned y=0;y<sy;++y){
   const auto v=rows[y];
   int Y=(int(f.yuv[v+u])-16)*298+128;
   const auto offset=chroma[y]+u/2;
   int U=int(f.yuv[offset])-128,V=int(f.yuv[offset+n/4])-128;
   auto* d=dst+3*((x+(W-sx)/2)*H+H-1-y-(H-sy)/2);
   d[2]=std::clamp((Y+409*V)>>8,0,255);
   d[1]=std::clamp((Y-100*U-208*V)>>8,0,255);
   d[0]=std::clamp((Y+516*U)>>8,0,255);
  }
 }
 swap(dst,false);
}
void playback(const char* name){
 enter(name);ButtonState p;
 auto poll=[&](){
  if(!aptMainLoop()||interrupted)return IntroControl::quit;
  padUpdate(&p);
  return p.down&(KEY_START|KEY_A|KEY_B)?IntroControl::skip:IntroControl::continue_playback;
 };
 IntroResult r;
 if(page=="boot")r=play_original_intro(root,poll,present);
 else if(page=="day")r=play_underground_prologue(root,poll,present);
 else r=play_career_movie(root,std::string(name)+".mad",poll,present);
 if(!life46::waitDisplay(GFX_TOP))throw Cancel{};
 logline("movie %s result=%u clips=%u frames=%u",name,unsigned(r.outcome),unsigned(r.movies_completed),frames);
 if(r.outcome==IntroOutcome::quit)throw Cancel{};
 require(r.outcome!=IntroOutcome::error,r.error);
 enter("career");
}
std::string profile_name(const std::string&,std::string& notice){
#ifdef SCRIPT
 (void)notice;return "StageRef";
#else
 leaveProfileDisplay();
 SwkbdState k;swkbdInit(&k,SWKBD_TYPE_NORMAL,2,12);
 swkbdSetHintText(&k,"Profile name");char input[48]={};
 auto button=swkbdInputText(&k,input,sizeof input);
 if(aptShouldClose()||!gspHasGpuRight())throw Cancel{};
 if(button!=SWKBD_BUTTON_CONFIRM)return {};
 if(!CareerProfiles::valid_name(input)){notice="Invalid profile name";return {};}
 return input;
#endif
}
// The loading presenter writes both screen buffers. Stop it before a
// main-thread APT poll can relinquish the display, and reuse the decoded page.
[[maybe_unused]] void loadingCheckpoint(){
 auto& loading=load26::page;
 if(loading.worker){
  loading.stop.store(true,std::memory_order_release);
  threadJoin(loading.worker,U64_MAX);threadFree(loading.worker);loading.worker=nullptr;
 }
 if(!life46::waitDisplay(GFX_TOP))throw Cancel{};
 appletMainLoop();
 loading.run();
}
void run(){
#ifdef LAP_METER
 // Boot directly into a transient prologue. No profile enumeration, load or save.
 auto rules=std::make_unique<CareerCatalog>();
 std::string error;
 require(rules->load(root,error),error);
 CareerProfile temporary;temporary.name="BENCH";
 const int rc=enterCareer(std::move(*rules),std::move(temporary),{});
 require(rc==0,"Benchmark stopped");
 return;
#else
 ButtonState pad;std::string frontend_error;
 FrontendClock frontend_clock;
 options33.load();
 playback("boot");
#ifdef MOVIES
 for(auto name:{"day","02_FAN_s","02_FAN_e","04_GUM_s"})playback(name);
 return;
#endif
 require(R_SUCCEEDED(mountCareer50()),"Cannot mount /3ds/UGData/career50.romfs");
 struct Mounted26 {~Mounted26(){load26::page.close();romfsExit();}} mounted26;
 std::optional<CareerProfileEntry> active_profile;
 bool returning=false;
 Quick40 quick;
 std::vector<CareerCar> otherCars;
 std::vector<FreeDriveCourse> otherCourses;
 std::unique_ptr<CareerCatalog> menu_catalog;
 std::unique_ptr<FrontendArt> artOwner;
 unsigned resident44=0;
 for(;;){
 load26::page.open("frontend",0);load26::page.run();
 event("art.begin");
 const bool reused44=bool(artOwner);
 const unsigned beforeArt44=mallinfo().uordblks;
 if(!artOwner)artOwner=std::make_unique<FrontendArt>();
 auto& art=*artOwner;
 require(art.load_startup(root,frontend_error,!returning||!active_profile),frontend_error);
 const unsigned loadedArt44=mallinfo().uordblks;
 const unsigned upload44=art.atlas().rgba.capacity();
 if(!reused44)resident44=loadedArt44>beforeArt44+upload44?loadedArt44-beforeArt44-upload44:0;
 load26::page.pulse();event("art.ready");
#ifdef SCRIPT
 CareerProfiles profiles("sdmc:/3ds/UG28Flow");
#else
 CareerProfiles profiles("sdmc:/3ds/UGCareer");
#endif
 if(!menu_catalog){
  loadingCheckpoint();
  menu_catalog=std::make_unique<CareerCatalog>();
  require(menu_catalog->load(root,frontend_error),frontend_error);event("catalog.ready");
 }else event("catalog.reused");
 HandheldUi gpu;FrontendUiFrame ui;
 load26::page.pulse();load26::page.close();
 appletMainLoop();
 gpu.setup(art.atlas());
 FrontendMenu menu(false,true,true);
 Soundtrack music;music.begin();
 if(!music.started)menu.song("","","");
 #include "choose.inc"
 if(returning){
  std::vector<CareerProfileEntry> entries;unsigned selected=0;
  require(profiles.list(entries,selected,frontend_error),frontend_error);
  if(selected<entries.size())active_profile=entries[selected];
 }
 if(!returning||!active_profile)for(;;){
  enter("title");frontend_clock.resume();
  while(appletMainLoop()){
   frontend_clock.sample(armTicksToNs(armGetSystemTick()));
   // The handheld splash copies the complete cached still on every frame.
   art.draw_startup_splash(surface(),frontend_clock.original_ticks());present_ui();
   padUpdate(&pad);if(pad.down&KEY_B)throw Cancel{};
   if(pad.down&(KEY_START|KEY_A))break;
  }
  enter("profile");
  if(choose_profile(true))break;
  leaveProfileDisplay();
 }
 art.release_startup_splash();
 bool stick_up=false,stick_down=false;
 for(;;){
  enter("main");frontend_clock.resume();
  FrontendAction action=FrontendAction::none;
  while(appletMainLoop()){
   auto elapsed=frontend_clock.sample(armTicksToNs(armGetSystemTick()));
   int track=music.current();
   if(track>=0&&track<26)menu.song(songs[track][0],songs[track][1],track==19?"Kings of Crunk":"");
   art.advance(float(elapsed/1.e9));art.record_ui(W,H,menu,ui);gpu.draw(ui);
   padUpdate(&pad);const auto down=padGetButtonsDown(&pad);
   #include "buttons.inc"
   action=menu.update(input);if(action!=FrontendAction::none)break;
  }
  if(action==FrontendAction::exit)throw Cancel{};
  if(action==FrontendAction::profiles){enter("profile");choose_profile(false);continue;}
  #include "menu33.inc"
  #include "quick40.inc"
#ifdef HUB_TEST40
  require(!menu_catalog->free_drive()&&menu_catalog->starters().size()==5,"failed to restore catalog");
  local40::Settings stored40{};
  require(local40::read(options33.file,stored40)&&stored40.bits==options33.bits(),"options not saved");
  logline("cancel40 restored count=5 settings=%u",stored40.bits);
#endif
  logline("open %s state=%u",active_profile->name.c_str(),unsigned(profile.page));
  if(profile.page==CareerPage::intro){
   enter("welcome");
   #include "welcome.inc"
   logline("welcome accepted=%u",unsigned(intro_accepted));
   if(!intro_accepted)continue;
  }
  music.end();gpu.close();
  if(profile.page==CareerPage::intro)playback("day");
  event("career.dispatch");
  auto rules=std::move(*menu_catalog);
  menu_catalog.reset();
  // Keep a conservative normal-heap reserve for long races. The PICA
  // textures, scene frames and transient atlas have already been freed.
  const unsigned live44=mallinfo().uordblks;
  const bool keep44=resident44<=5*1024*1024&&__ctru_heap_size>=live44+54*1024*1024;
  logline("art44 reuse=%u keep=%u bytes=%u upload=%u live=%u heap=%u",unsigned(reused44),unsigned(keep44),resident44,upload44,live44,__ctru_heap_size);
  if(!keep44)artOwner.reset();
  const int result=enterCareer(std::move(rules),std::move(profile),filename);
  if(result==8)throw Cancel{};
  if(result==9){
   if(rules.free_drive())rules.swap_lists40(otherCars,otherCourses);
   menu_catalog=std::make_unique<CareerCatalog>(std::move(rules));
#if defined(LOOP40)||defined(PRIZE46)
   require(!menu_catalog->free_drive()&&menu_catalog->starters().size()==5,"career list not restored");
   CareerProfile restored40;
   require(load_career(active_profile->base,*menu_catalog,restored40,frontend_error),frontend_error);
   logline("loop40 career restored car=%s bank=%u",restored40.car.c_str(),unsigned(restored40.bank));
#endif
   returning=true;event("career.back");
#ifdef LOOP40
   static unsigned turns40=0;
   if(++turns40==7){event("done");return;}
#elif defined(PRIZE46)
   static unsigned runs46=0;
   if(++runs46==10){event("done");return;}
#elif defined(QUICK_TEST40)||defined(CUSTOM_TEST40)||defined(HUB_TEST40)
   event("done");return;
#endif
   break;
  }
  require(!result,"Career stopped. Check ug-launch.log");
  return;
 }
 }
#endif
}
}
void careerTrace(const char* fmt,...){
#ifndef SCRIPT
 if(!strncmp(fmt,"preview ",8)||!strncmp(fmt,"garage page=",12))return;
#endif
 if(!journal)return;
 std::fprintf(journal,"%lu ",static_cast<unsigned long>(osGetTime()%10000000));
 va_list args;va_start(args,fmt);std::vfprintf(journal,fmt,args);va_end(args);
 std::fputc('\n',journal);std::fflush(journal);
}
int careerMovie(const std::string& movie){
 if(movie.size()<5||movie.substr(movie.size()-4)!=".mad")return 3;
 try{playback(movie.substr(0,movie.size()-4).c_str());return 0;}
 catch(const Cancel&){return 8;}
 catch(const std::exception& e){logline("media error %s",e.what());return 3;}
}
extern "C" void trace_decoder(bool worker){logline("decode worker=%u",unsigned(worker));}
extern "C" void trace_pcm(const char* device,unsigned head,unsigned peak,unsigned miss){
 logline("audio %s played=%u peak=%u miss=%u pictures=%u",device,head,peak,miss,frames);
}
int main(){
 gfxInitDefault();gfxSet3D(false);osSetSpeedupEnable(true);
 // The debug console selects 16-bit pixels. Both GPU targets and loading screens use BGR8.
 for(int i=0;i<2;++i){
  std::memset(gfxGetFramebuffer(GFX_BOTTOM,GFX_LEFT,nullptr,nullptr),0,320*240*3);
  gfxFlushBuffers();gfxScreenSwapBuffers(GFX_BOTTOM,false);gspWaitForVBlank();
 }
#if defined(LAP_METER) && !defined(METER_SMOKE)
 journal=nullptr;
#elif defined(SCRIPT) || defined(METER_SMOKE)
 journal=std::fopen("sdmc:/ug-flow.log","wb");
#else
 journal=std::fopen("sdmc:/ug-launch.log","wb");

#endif
 life46::Hook hook;hook.attach(life,nullptr);
 [[maybe_unused]] bool failure=false;
 try{run();event("done");}
 catch(const Cancel&){event("quit");}
 catch(const std::exception& e){
  logline("failed %s",e.what());
  if(!interrupted&&life46::live()){
   failure=true;consoleInit(GFX_BOTTOM,nullptr);std::printf("%s\n",e.what());
  }
 }
#ifndef SCRIPT
 if(failure&&!interrupted&&aptIsActive()&&!aptShouldClose()){
  std::printf("Press START to exit.\n");
  while(aptMainLoop()&&life46::live()){hidScanInput();if(hidKeysDown()&KEY_START)break;gspWaitForVBlank();}
 }
#endif
 hook.reset();if(journal){std::fclose(journal);journal=nullptr;}
 gfxExit();return 0;
}
