#include <3ds.h>
#include <citro2d.h>
#include <citro3d.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <algorithm>
#include <vector>
using namespace std;
extern "C" const u32 road_shader[],road_shader_size;
extern "C" const u32 static_shader[],static_shader_size;
#include "gpu_program42.h"
#include "apt46.h"
#include "pica46.h"
static GpuProgram42 worldShader;
static int staticMatrix;
static void bindStatic(const C3D_Mtx& packed){
 C3D_BindProgram(&worldShader.program);
 C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER,staticMatrix,&packed);
}
#include "course.h"
#include "nfsu/race_result.h"
static nfsu::RaceResultStatistics raceStats;
extern void careerTrace(const char*,...);
extern int careerMovie(const string&);
#include "assist.h"
#include "campaign.h"
#include "profile44.h"
#include "press.h"
#include "load26.h"
static bool fenceGrid();
static Campaign campaign;
static string activeGrid="romfs:/",visualDir="romfs:/",roadDir="romfs:/",audioDir="romfs:/";
static bool customWorld=false,showcase=false,resourceChanged=false;
static unsigned roadKey=1,worldKey=99,driftScore=0,shiftLatch=0;
static void resetTrafficLod();
static bool prepareGrid();
static bool outputReady=false;
static unsigned gridCars=10,firstTraffic=4;
static unsigned raceNumber=0,roundNumber=0;
static string playerName="INTEGRA";
#include "nfsu/race_hud.h"
static nfsu::RaceHudAtlas atlas;static nfsu::RaceHudFrame hudData;static nfsu::RaceMinimapState mini;
#include "player.h"
// A missing soundtrack index or decoder thread is not an output failure.
static bool ensureOutput(square::Player& output){
 if(output.initialized||output.legacy)return true;
 if(R_SUCCEEDED(ndspInit())){
  output.initialized=true;
  ndspSetOutputMode(NDSP_OUTPUT_STEREO);
  return true;
 }
 if(csndInit()!=0)return false;
 output.channels[0]=output.channels[1]=-1;
 output.legacy=true;
 return true;
}
#include "layout50.h"
#include "sound.h"

static square::Drive engine;
static square::GridStream gridStream;
static square::Player music;
static RouteView routeView;
static auto& path=routeView.path;
static float& looplen=routeView.looplen;
static float& progress=routeView.progress;
static double budget=0;

#include "world_checks.h"
struct Snap {float s;u32 first,n;};
struct Batch {u32 first,n,tex,bank;float x,y,z,r;};
struct Header {u32 magic,path,snaps,batches,cars,calls,vertices,indices;};

static vector<Snap> snaps;
static vector<Batch> batches;
static vector<u32> cars,seq;
static vector<C3D_Tex> tex;
static u8 *verts;
static u16 *idx;
static unsigned indexCount=0,vertexBytes=0;

static C3D_RenderTarget *top,*bot;
static GpuProgram42 roadShader;
static int mvp,lightScroll;
static float speed=0;
static int lap=1,rate=0;
struct FrameCost {
#ifdef WORK_CHECK
 unsigned cut[4]{};
#endif
 u64 marks[7]{},sums[6]{};
 bool parallel=false;
 unsigned draws=0,tris=0,totalDraws=0,totalTris=0,n=0,steps=0;
 int sim=0,render=0,wait=0,objects=0,gpu=0;
 float gpuSum=0;
 unsigned gpuFrames=0;
 u64 joined=0,built=0,ticksJoin=0,ticksPrep=0,ticksFence=0,parallelEnd=0,ticksConcurrent=0;
 unsigned scheduled=0;
 void resetWindow(){
  for(auto& t:sums)t=0;
  n=steps=draws=tris=totalDraws=totalTris=gpuFrames=0;
  scheduled=0;ticksConcurrent=0;
  work=ticksJoin=ticksPrep=ticksFence=0;gpuSum=0;
 }
 void mark(unsigned i){marks[i]=svcGetSystemTick();}
 u64 work=0;
 void finish(u64 elapsed){
  ticksConcurrent+=parallelEnd-marks[2];ticksJoin+=joined-parallelEnd;ticksPrep+=built-joined;ticksFence+=marks[3]-built;
  work+=elapsed;
  for(int j=0;j<6;j++)sums[j]+=marks[j+1]-marks[j];
  totalDraws+=draws;totalTris+=tris;draws=tris=0;
  if(++n<60)return;
#ifdef TEST32
  careerTrace("parallel33 frames=%u early=%u",unsigned(n),scheduled);
#endif
  auto ms=[&](int i){return int(sums[i]*(10000./SYSCLOCK_ARM11)/n+.5);};
  gpu=gpuFrames?int(gpuSum*10/gpuFrames+.5f):0;
  sim=int(work*(10000./SYSCLOCK_ARM11)/n+.5);work=0;render=ms(3)+ms(4)+ms(5);wait=ms(2);objects=totalDraws/n;
#ifdef MEASURE
  auto unit=[&](u64 t){return int(t*(10000./SYSCLOCK_ARM11)/n+.5);};
  char buf[268];snprintf(buf,sizeof buf,"cost tenth-ms sim %d dispatch %d prejoin %d started %u join %d prep %d fence %d scene %d hud %d end %d draws %d tris %d ticks %d gpu %d samples %u",sim,ms(1),unit(ticksConcurrent),scheduled,unit(ticksJoin),unit(ticksPrep),unit(ticksFence),ms(3),ms(4),ms(5),objects,totalTris/n,steps,gpu,gpuFrames);
  if(auto f=fopen("sdmc:/ui-mix.log","a")){fprintf(f,"%s\n",buf);fclose(f);}
#endif
  resetWindow();
 }
} cost;
static bool stats=false;
static bool automatic=true,paused=false;
static C3D_Mtx proj;
static u32 loaded=0;
static void note(const char* m,int n=0){
#ifdef MEASURE
 FILE*f=fopen("sdmc:/ui-mix.log","a");
 if(f){fprintf(f,"%s %d\n",m,n);fclose(f);}
#else
 (void)m;(void)n;
#endif
}
static void boot(int stage){note("stage",stage);load26::page.pulse();}
#include "overlay.h"
// Packed skyline vertices use four units per metre. The road and near
// buildings retain the original precision of this track.
static u32 backdropBank=~0u;
static unsigned texShift=10,texMask=1023;
static constexpr unsigned baseCapacity=212992;
static unsigned capacity=baseCapacity;
// On large tracks only the compact list is PICA input. Retain immutable
// backing indices in ordinary RAM and bound the worst frame before drawing.
static unique_ptr<u16[]> hostIndices;
static u16* streamed=nullptr;
static u16* spare=nullptr;
static unsigned streamCount=0;
// Full published visibility is retained for off-line and reverse cameras.
// Sector indices are read only by the CPU. The GPU sees the compact stream.
struct Aim {float x,y,z,dx,dy;};
struct Span {u32 first,n;};
static vector<Aim> aims;
static vector<Span> spans;
static vector<u16> lists;
static bool readViews(){
 ifstream f("romfs:/view.bin",ios::binary);
 auto take=[&](void* dest,size_t n){return dest&&bool(f.read((char*)dest,n));};
 // Load one bit per potential triangle only for new partial groups. Expand
 // once against the SD index buffer. No disk access or mask scans in a race.
 u32 h[5];
 if(!take(h,20)||h[0]!=0x324c5356||h[1]!=snaps.size()||h[2]!=seq.size()||
    !h[3]||h[3]>5000000||!h[4]||h[4]>4000000)return false;
 aims.resize(h[1]);spans.resize(h[2]);lists.resize(h[3]);
 vector<u8> codes(h[4]);
 if(!take(aims.data(),sizeof(Aim)*h[1])||!take(codes.data(),h[4]))return false;
 unsigned pos=0,used=0;
 for(unsigned i=0;i<spans.size();i++){
  if(pos>=codes.size())return false;
  const auto& g=batches[seq[i]];
  auto& s=spans[i];
  switch(codes[pos++]){
  case 0:s={~0u,g.n};break;
  case 1:s={0,0};break;
  case 2:{
   unsigned bytes=(g.n/3+7)/8;
   if(bytes>codes.size()-pos||g.n%3)return false;
   s={used,0};
   for(unsigned j=0;j<g.n/3;j++)if(codes[pos+j/8]&(1u<<(j%8))){
    if(lists.size()-used<3)return false;
    memcpy(lists.data()+used,idx+g.first+j*3,6);used+=3;
   }
   s.n=used-s.first;pos+=bytes;break;
  }
  case 3:{
   if(codes.size()-pos<3)return false;
   unsigned ref=codes[pos]|(codes[pos+1]<<8)|(codes[pos+2]<<16);
   if(ref>=i||spans[ref].first==~0u||spans[ref].n>g.n)return false;
   s=spans[ref];pos+=3;break;
  }
  default:return false;
  }
 }
 return used==lists.size()&&pos==codes.size();
}
#include "pose.h"
#include "paving.h"
#include "uv33.h"
#include <memory>
#include "visible.h"
#include "clip.h"
#include "texdraw22.h"
#include "glints.h"
static vector<u32> wideStart;
static vector<u16> wideIds;
static vector<u32> skyStart;
static vector<u16> skyIds,skyBefore;
static bool skyTable(){
 skyStart.clear();skyIds.clear();skyBefore.clear();
 if(!customWorld || roadKey==3 || roadKey==13 || roadKey>=1300)return true;
 ifstream f(roadDir+"sky.bin",ios::binary);
 skyStart.resize(snaps.size()+1);
 if(!f.read((char*)skyStart.data(),4*skyStart.size())||skyStart[0]||
     skyStart.back()>800000||!is_sorted(skyStart.begin(),skyStart.end()))return false;
 skyIds.resize(skyStart.back());
 if(!skyIds.empty()&&!f.read((char*)skyIds.data(),2*skyIds.size()))return false;
 for(auto i:skyIds)if(i>=batches.size()||batches[i].tex>texMask)return false;
 // Both streams are sorted by pass, bank, texture and ID. Compute the
 // merge positions once to avoid a second sequence of material changes.
 skyBefore.resize(skyIds.size());
 vector<u16> member(batches.size(),0xffff);
 for(unsigned s=0;s<snaps.size();++s){
  const auto& sn=snaps[s];
  if(sn.n>=0x8000||sn.first>wideIds.size()||sn.n>wideIds.size()-sn.first)return false;
  for(unsigned t=0;t<sn.n;++t){
   const unsigned id=wideIds[sn.first+t];if(id>=member.size())return false;
   member[id]=u16(s);
  }
  unsigned k=0;
  for(unsigned j=skyStart[s];j<skyStart[s+1];++j){
   const auto& far=batches[skyIds[j]];
   while(k<sn.n){
     const auto& a=batches[wideIds[sn.first+k]];
     if(a.tex>texMask||a.bank>far.bank||(a.bank==far.bank&&a.tex>=far.tex))break;
     ++k;
   }
   skyBefore[j]=u16(k|(member[skyIds[j]]==s?0x8000:0));
  }
 }
 return true;
}
static vector<Way> sideEyes;
// Same station ordering as wide.bin. Each batch keeps its own index order.
// A row code of zero is an intact group, one is hidden and two is partial.
static vector<u8> turnData;
static vector<u32> turnStart;
#include "residence22.h"
static unsigned skipped22=0,packUs22=0;
static bool turnTable(){
 ifstream f(customWorld?"romfs:/sight/"+to_string(roadKey)+".bin":"romfs:/turn.bin",ios::binary);
 u32 h[4];
 if(!f.read((char*)h,sizeof h)||h[0]!=0x314e5254||h[1]+1!=wideStart.size()||
    h[2]!=wideIds.size()||h[3]<h[2]||h[3]>8000000)return false;
 if(customWorld&&!f.read((char*)aims.data(),sizeof(Aim)*aims.size()))return false;
 turnStart.resize(wideStart.size());turnData.resize(h[3]);
 if(!f.read((char*)turnStart.data(),4*turnStart.size())||
    !f.read((char*)turnData.data(),h[3]))return false;
 size_t pos=0;
 for(unsigned i=0;i<h[1];++i){
  if(turnStart[i]!=pos)return false;
  for(unsigned j=wideStart[i];j<wideStart[i+1];++j){
   if(pos>=turnData.size())return false;
   unsigned code=turnData[pos++];
   if(code>2)return false;
   if(code==2)pos+=(batches[wideIds[j]].n/3+7)/8;
  }
 }
 return pos==turnData.size()&&pos==turnStart.back();
}
static bool wideTable(){
 ifstream f("romfs:/wide.bin",ios::binary);
 u32 h[4];
 if(!f.read((char*)h,sizeof h)||h[0]!=0x31444e52||h[1]<snaps.size()||h[1]>snaps.size()+512||
    h[2]<seq.size()||h[2]>2000000||h[3]!=batches.size())return false;
 sideEyes.resize(h[1]-snaps.size());
 if(!f.read((char*)sideEyes.data(),sideEyes.size()*sizeof(Way)))return false;
 wideStart.resize(h[1]+1);wideIds.resize(h[2]);
 if(!f.read((char*)wideStart.data(),wideStart.size()*4)||
    !f.read((char*)wideIds.data(),wideIds.size()*2)||wideStart.front()||
    wideStart.back()!=wideIds.size()||!is_sorted(wideStart.begin(),wideStart.end()))return false;
 for(auto k:wideIds)if(k>=batches.size())return false;
 return true;
}
static bool sightTable(unsigned totalIndices,unsigned totalVerts){
 if(!skyTable())return false;
 if(customWorld){
  if(hostIndices){
   size_t maximum=0;
   for(auto& sn:snaps){
    size_t count=0;
    for(unsigned i=sn.first;i<sn.first+sn.n;++i)count+=batches[wideIds[i]].n;
    if(!skyStart.empty()){
      auto st=&sn-snaps.data();
      for(unsigned j=skyStart[st];j<skyStart[st+1];++j)count+=batches[skyIds[j]].n;
    }
    maximum=max(maximum,count);
   }
   if(maximum>1550000)return false;
   capacity=baseCapacity+unsigned(maximum);
  }
  streamed=(u16*)linearAlloc(capacity*2);
  if(!streamed)return false;
  aims.assign(snaps.size(),{});wideStart.resize(snaps.size()+1);
  for(unsigned i=0;i<snaps.size();++i)wideStart[i]=snaps[i].first;
  wideStart.back()=wideIds.size();
  if(!is_sorted(wideStart.begin(),wideStart.end()))return false;
  for(auto id:wideIds)if(id>=batches.size())return false;
  turnData.clear();turnStart.clear();
  if(roadKey!=3&&roadKey!=13&&roadKey<1300){
#if defined(PULSE) && !defined(LIVE_HID)
   if(ifstream("sdmc:/ug-nomask.flag"))return true;
#endif
   if(!turnTable()){
    turnData.clear();turnStart.clear();
    careerTrace("visibility fallback %u",roadKey);
   }else note("visibility",turnData.size());
  }
  return true;
 }
 FILE* f=fopen("romfs:/sight.bin","rb");
 if(!f)return false;
 u32 h[5]={};
 if(fread(h,4,5,f)!=5||h[0]!=0x33534956||h[1]!=snaps.size()||h[2]!=batches.size()||h[3]>1800000||h[4]>60000){fclose(f);return false;}
 batches.resize(h[2]+h[4]);
 if(fread(batches.data()+h[2],sizeof(Batch),h[4],f)!=h[4]){fclose(f);return false;}
 for(unsigned i=h[2];i<batches.size();i++){
  auto& b=batches[i];
  if(!validWorldBatch(b,idx,totalIndices,totalVerts)||b.tex>=4096||b.tex%1024>=tex.size()){
   careerTrace("invalid sight road=%u batch=%u",roadKey,i);fclose(f);return false;
  }
 }
 vector<u32> starts(snaps.size()+1);
 seq.resize(h[3]);
 bool ok=fread(starts.data(),4,starts.size(),f)==starts.size()&&
         fread(seq.data(),4,seq.size(),f)==seq.size()&&starts.front()==0&&starts.back()==seq.size();
 fclose(f);if(!ok)return false;
 for(unsigned i=0;i<snaps.size();i++){
  if(starts[i]>starts[i+1])return false;
  snaps[i].first=starts[i];snaps[i].n=starts[i+1]-starts[i];
 }
 for(auto id:seq)if(id>=batches.size())return false;
 if(!wideTable()||!readViews()||!turnTable())return false;
 // This layout has separate forward and off-route lists, including
 // split batches. Retain their original membership and visibility masks.
 ifstream extra("romfs:/olympic30.bin",ios::binary);
 skyStart.resize(wideStart.size());
 if(!extra.read((char*)skyStart.data(),4*skyStart.size())||skyStart.front()||
    !is_sorted(skyStart.begin(),skyStart.end())||skyStart.back()>800000)return false;
 skyIds.resize(skyStart.back());skyBefore.resize(skyIds.size());
 if(!extra.read((char*)skyIds.data(),2*skyIds.size())||
    !extra.read((char*)skyBefore.data(),2*skyBefore.size()))return false;
 for(auto id:skyIds)if(id>=batches.size())return false;
 return true;
}
#include "leaf.h"
#include "detail.h"
#include "detail40.h"
static bool load(){
 boot(5);
 FILE*f=fopen((customWorld?roadDir+"square.bin":string("sdmc:/3ds/SquareData/v2/square.bin")).c_str(),"rb");
 if(!f){boot(91);return false;}
 unique_ptr<FILE,int(*)(FILE*)> worldFile(f,fclose);
 boot(6);setvbuf(f,nullptr,_IOFBF,65536);

 if(!f)return false;
 auto read=[&](void* dest,size_t size){if(!dest)return false;
  while(size){
   size_t chunk=min(size,size_t(0x40000));
   if(fread(dest,1,chunk,f)!=chunk)return false;
   size-=chunk;dest=(char*)dest+chunk;
  }return true;};
 Header h;
 if(!read(&h,sizeof h)||h.magic!=0x324c5351||h.path<16||h.path>8192||!h.snaps||h.snaps>2048||
    !validWorldCounts(h.batches,h.calls,customWorld)||h.vertices>2000000||h.indices>4100000||h.cars>1024)return false;
 boot(7);path.resize(h.path);snaps.resize(h.snaps);batches.resize(h.batches);cars.resize(h.cars);if(customWorld)wideIds.resize(h.calls);else seq.resize(h.calls);
 if(!read(path.data(),h.path*sizeof(Way))||!read(snaps.data(),h.snaps*sizeof(Snap))||
    !read(batches.data(),sizeof(Batch)*h.batches)||!read(cars.data(),4*h.cars) )return false;
 // The packed IDs fit in u16. Decode straight into the resident table,
 // without simultaneously retaining millions of wide IDs and narrow IDs.
 if(customWorld){
   u32 chunk[1024];
   for(unsigned off=0;off<h.calls;){
    unsigned take=min(1024u,unsigned(h.calls-off));
    if(!read(chunk,4*take))return false;
    for(unsigned j=0;j<take;j++){
     if(chunk[j]>=h.batches)return false;
     wideIds[off+j]=u16(chunk[j]);
    }
    off+=take;
   }
 }else if(!read(seq.data(),4*h.calls))return false;
 routeView.point=roadKey==2||roadKey==4||roadKey==92||roadKey==11||roadKey==12||(roadKey>=1100&&roadKey<1300);
 looplen=path.back().s+(routeView.point?0.f:hypotf(path.back().x-path[0].x,path.back().y-path[0].y));
 note("linear",linearSpaceFree());
 boot(8);vertexBytes=16*h.vertices;verts=(u8*)linearAlloc(vertexBytes+128);
 indexCount=h.indices;
 if(customWorld&&h.indices>=2100000){
  hostIndices.reset(new(nothrow) u16[h.indices]);
  idx=hostIndices.get();
 }else idx=(u16*)linearAlloc(2*h.indices);
 if(!read(verts,16*h.vertices))return false;
 boot(9);if(!read(idx,2*h.indices))return false;
 boot(10);
 u32 n=0;
 if(!read(&n,4)||!n||n>1200)return false;
 texShift=n<=1024?10:11;texMask=(1u<<texShift)-1;
 for(unsigned i=0;i<batches.size();++i){
  const auto& b=batches[i];
  if((b.tex&texMask)>=n||(b.tex>>texShift)>=4||!validWorldBatch(b,idx,h.indices,h.vertices)){
   careerTrace("invalid world road=%u batch=%u",roadKey,i);return false;
  }
 }
 for(auto& s:snaps)if(s.first>=h.calls||s.n>h.calls-s.first)return false;
 for(auto v:cars)if(v>=h.batches)return false;
 for(auto v:seq)if(v>=h.batches)return false;
 // Olympic also needs a primary index stream for paving, wet lights and
 // projected effects. Reserve it before optional texture upgrades.
 if(!customWorld){
  streamed=(u16*)linearAlloc(capacity*sizeof(u16));
  if(!streamed){careerTrace("primary index allocation failed");return false;}
 }
 LeafLevels leaves;if(!customWorld)leaves.open(n);
 tex.resize(n);
 for(auto& t:tex){
  u32 w=0,y=0,m=0;
  if(!read(&w,4)||!read(&y,4)||!read(&m,4)||w>256||y>256||!C3D_TexInit(&t,w,y,m?GPU_RGBA4:GPU_RGBA5551))return false;
  ++loaded;if(loaded%150==0)boot(10+loaded/150);
  if(!read(t.data,w*y*2))return false;
  C3D_TexSetFilter(&t,GPU_LINEAR,GPU_LINEAR);
  C3D_TexSetWrap(&t,GPU_REPEAT,GPU_REPEAT);
  if(!customWorld)leaves.upgrade(&t-tex.data(),t);
 }
 note("cutout mips",leaves.used);note("mip bytes",leaves.extra);
 backdropBank=~0u;
 if(customWorld&&(!read(&backdropBank,4)||(backdropBank!=~0u&&backdropBank>=h.vertices))){
    return false;
 }
 worldFile.reset();boot(15);
#ifdef ALL_VIEWS33
 careerTrace("loading33 visibility %u",roadKey);
#endif
 if(!sightTable(h.indices,h.vertices)){careerTrace("visibility failed");return false;}
#ifdef ALL_VIEWS33
 careerTrace("loading33 road %u",roadKey);
#endif
 if(!paving.load(h.vertices)){careerTrace("paving failed");return false;}
#ifdef ALL_VIEWS33
 careerTrace("loading33 glints %u",roadKey);
#endif
 if(!glints.load()){careerTrace("glints failed");return false;}
 if(!wideUv.load()){
  wideUv.release();
#ifdef NFSU_3DS_EDITION
  careerTrace("uv33 invalid road=%u",roadKey);return false;
#else
  careerTrace("uv33 fallback road=%u",roadKey);
#endif
 }
 cityClip.init(h.vertices);resident22.load();textureDraw22.setup();note("available",linearSpaceFree());
 return true;
}

static nfsu::RaceRouteDriver eventPilot;
#include "dragpilot.h"
static DragPilot dragPilot;
static LineGuide guide;
#include "drive_input.h"
#include "nfsu/drive_session.h"
#ifdef SLIDE
static int sweep=0;
#endif
static bool moveCar(float delta,u32 held,int x){
 if(manualRequest(delta,held,engine.drift()?driftAxis(x):stickValue(x),engine.drag(),
                  shiftLatch|raceKeys.size,raceKeys.pending))automatic=false;
 // Normal gameplay publishes one controller sample per measured world frame.
 // Only offline route pilots and old fixed-tick fixtures retain tick debt.
#if defined(SCRIPT) && !defined(LIVE_HID) && !defined(LIVE_TRACE)
 budget+=delta;
 while(budget>=square::dt){
  constexpr double interval=square::dt;
#else
 if(delta>0){
  const double interval=engine.clock.advance(uint64_t(delta*1000000.+.5));
  budget=square::dt;
#endif
  const auto buttons=raceKeys.step(held);
  auto input=racePad(buttons,x,engine.drag(),engine.drift());
#ifdef SCRIPT
  auto f=!automatic||engine.event>=2?input:pilotTry==0?testDrive(routeView,58.f,40.f,.45f,2.4f,25.f):
         pilotTry==1?testDrive(routeView,60.f,40.f,.47f,2.35f,23.f):
         pilotTry==2?testDrive(routeView,56.f,42.f,.52f,2.3f,24.f):
         testDrive(routeView,61.f,38.f,.44f,2.5f,24.f);
#else
  auto f=automatic&&engine.event<2?routeView.automatic():input;
#endif
  if(automatic&&engine.drift())f=eventPilot.sample(*engine.session);
  if(automatic&&(engine.event>=2&&!engine.drag()&&!engine.drift()))f=guide.sample(engine,engine.race.slot.track==1102||engine.race.slot.track==1005?46.f:42.f);
  if(engine.drag()){
   if(automatic)f=dragPilot.sample(engine);
#ifdef LANE_TEST
   // One extra controller input in the diagnostic tournament replay.
   if(roundNumber==2&&engine.frame==1100){
    f.pads[0].axes[unsigned(nfsu::GamepadAxis::left_x)]=32767;
   }
#endif
  }
  // The pilot drives the selected transmission too. Keep the player's input
  // mapping when they take over with X, steering or a pedal.
  if(automatic&&engine.manual&&engine.session->timing().go_valid){
   const auto& v=engine.state();
   const float up=engine.session->drag_upshift_rpm();
   // The auto pilot alone checks its gear every 200 ms of world time.
   const auto now=engine.session->timing().step_ticks;
   if(now>=engine.assistShiftAt){
    engine.assistShiftAt=now+800;
    if(v.gear<2||(up>0&&v.engine_rpm>=up))shiftLatch|=KEY_DUP;
    else if(v.gear>2&&v.engine_rpm<2200)shiftLatch|=KEY_DDOWN;
   }
  }
  if(engine.drag()||engine.manual){
   shiftLatch|=raceKeys.nextShift();
   raceKeys.shifted=shiftLatch;
   applyShift(f,shiftLatch);
  }
  if(buttons&KEY_CSTICK_DOWN)f.pads[0].buttons|=nfsu::gamepad_button_bit(nfsu::GamepadButton::stick_right);
  if(raceKeys.view){
   f.pads[0].buttons|=nfsu::gamepad_button_bit(nfsu::GamepadButton::face_north);
   raceKeys.view=false;
  }
  ++cost.steps;
  if(!engine.step(f,interval))return false;
#ifdef SLIDE
  {
   const auto& s=*engine.session;auto& c=s.car();auto& w=s.style().item(0);auto& m=s.telemetry().model;
   if(engine.frame>640&&((engine.frame-1)%2==0||engine.frame<670)){
    careerTrace("slide %d,%u,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d",sweep,engine.frame-1,
      int(c.owner_speeds.magnitude*360+.5),int(c.engine_rpm+.5),int(m.throttle*100+.5),int(m.handbrake),
      int(c.position.x*1000),int(c.position.y*1000),int(s.steering_result().angle),int(c.owner_slip_angle*10000),
      int(c.wheels[2].drift_grip*10000),int(w.phase),int(w.points),int(w.total));
   }
  }
#endif
  if(raceNumber&&!campaign.catalog.free_drive())raceStats.observe(*engine.session);
  motor.fx.tick(*engine.session);
  motor.rivals.tick(*engine.session);
  budget-=square::dt;
  // Manual steering does not sample the render spline. Refresh only the
  // final pose unless the following simulation step needs this abscissa.
  if(budget<square::dt||(automatic&&engine.event<2))routeView.refresh(engine);
 }
 speed=routeView.car.speed;
 lap=clamp(engine.session->progress().lap+1,1,99);
 return true;
}
static u32 rgb(int r,int g,int b,int a=255){return C2D_Color32(r,g,b,a);}
static void bar(float x,float y,float w,float h,u32 c){overlay.rect(x,y,w,h,c,c,c,c);}
// One-shot menu speech. Keep its DMA buffer alive until playback stops.
struct CareerSpeech {
 static constexpr long capacity=448*1024;
 s16* arena=nullptr;
 bool reserve(){arena=(s16*)linearAlloc(capacity);return arena!=nullptr;}
 void release(){stop();if(arena)linearFree(arena);arena=nullptr;}
 s16* data=nullptr;
 int ch=-1,group=-1;bool legacy=false;
 ndspWaveBuf wave{};
 u64 end=0;
 void stop(){
  if(!data)return;
  if(ch>=0){
   if(legacy){square::AudioGuard lock;CSND_SetPlayState(ch,0);csndExecCmds(true);}
   else {ndspChnWaveBufClear(ch);ndspChnReset(ch);}
  }
  data=nullptr;music.duck(0);ch=-1;group=-1;
 }
 bool active(){
  if(!data)return false;
  if(legacy?svcGetSystemTick()<end:(wave.status!=NDSP_WBUF_DONE&&svcGetSystemTick()<end+SYSCLOCK_ARM11))return true;
  careerTrace("voice end %d",group);stop();return false;
 }
 bool play(int line){
  stop();
  if(line<0||(!music.initialized&&!music.legacy))return false;
  auto path="romfs:/line"+to_string(line)+".pcm";
  FILE* stream=fopen(path.c_str(),"rb");if(!stream)return false;
  fseek(stream,0,SEEK_END);auto bytes=ftell(stream);rewind(stream);
  if(bytes>0&&bytes<=capacity&&!(bytes&3))data=arena;
  bool loaded=data&&fread(data,1,bytes,stream)==unsigned(bytes);
  fclose(stream);
  if(!loaded||R_FAILED(GSPGPU_FlushDataCache(data,bytes))){stop();return false;}
  legacy=music.legacy;
  if(legacy){
   for(int i=31;i>=0;--i)
    if((csndChannels&(1u<<i))&&i!=music.channels[0]&&i!=music.channels[1]&&i!=motor.channel){ch=i;break;}
   if(ch<0){stop();return false;}
   bool ok=false;
   {square::AudioGuard lock;ok=csndPlaySound(ch,SOUND_ONE_SHOT|SOUND_FORMAT_16BIT|SOUND_LINEAR_INTERP,
                     24000,1.f,0.f,data,data,bytes)==0;}
   if(!ok){stop();return false;}
  }else{
   ch=2;ndspChnReset(ch);ndspChnSetRate(ch,24000);
   ndspChnSetFormat(ch,NDSP_FORMAT_MONO_PCM16);ndspChnSetInterp(ch,NDSP_INTERP_LINEAR);
   float mix[12]={1.f,1.f};ndspChnSetMix(ch,mix);
   wave={};wave.data_vaddr=data;wave.nsamples=bytes/2;ndspChnWaveBufAdd(ch,&wave);
  }
  end=svcGetSystemTick()+u64(bytes)*SYSCLOCK_ARM11/48000;music.duck(end);
  group=line;careerTrace("voice %d bytes=%ld",line,bytes);return true;
 }
};
static CareerSpeech speech;
#include "menu_sound.h"
#include "room.h"
#include "settings33.h"
#include "garage.h"
#include "book33.h"
#if defined(TEST32) && defined(WIDE_REFERENCE32)
static constexpr bool unfiltered=true;
#elif defined(ALL_VIEWS33) || defined(PAIR) || defined(CORNER_METER)
static bool unfiltered=false;
#else
static constexpr bool unfiltered=false;
#endif
#include "vehicles.h"
#include "mobile.h"
#include "finish_font.h"
#include "simulation.h"
#include "opening_gpu.h"
#include "drive_log.h"
#ifdef LAP_METER
#include "lapmeter.h"
#endif
#if defined(APRON) || defined(CORNER_METER)
#ifdef APRON
static bool legacy=false;
#endif
static void look(int frame){
 static constexpr float locations[][5]={
  {-544,-352,56.5f,-1.51f,1983},{-551,-379,57.8f,-.82f,2010},
  {-536,-402,59.1f,-.64f,2027},{-440,106,42.4f,0.f,1320},
  {-425,105,42.3f,3.14f,1300},{-655,-139,56.7f,1.65f,1750},
  {-670,-143,57.f,-1.58f,1745},{-673,-119,57.f,1.63f,1720},
  {-200,-539,61.5f,1.57f,2424},{-46,-541,60.4f,3.12f,2588},
  {-184,-540,61.4f,3.14f,2442},{-446,115,52.4f,0,1342},
  {-649,-150,56.7f,-1.56f,1750},{-206,-492,61.9f,1.55f,2420},
  {23,-452,60.4f,1.65f,2720},{-260,98,49.8f,0,1130},
 };
 int sample=(frame-70)/6;
#if defined(PAIR) || defined(CORNER_METER)
 unfiltered=sample%2==0;
#else
 legacy=sample%2==0;
#endif
 const auto& p=locations[sample/2];
 auto& c=scene.camera;
 c.eye.x=square::ox+p[0];c.eye.y=square::oy+p[1];c.eye.z=p[2];
 c.forward.x=cosf(p[3]);c.forward.y=sinf(p[3]);c.forward.z=-.14f;
 c.up.x=0;c.up.y=0;c.up.z=1;c.fov=11473;
 scene.distance=p[4];scene.n=0;
}
#endif
// Prepare the next static draw list during the preceding GPU submission.
// All data used here is from scene.capture(). No Citro3D commands appear
// before the fence. On a low-memory launch, keep the serialized path.
#include "turn31.h"
#include "props46.h"
#include "stream46.h"
struct StaticDraws {
 struct Cmd {Batch b;const u16* data;};
 vector<Cmd> commands;
 C3D_Mtx world;
 float cx,cy,cz,dx,dy,ax,ay,edge,height;
 unsigned road;
 struct StaticKey {
  C3D_Mtx world;
  float x,y,z,dx,dy,dz,edge;
  unsigned station,flags;
 } last{};
 bool valid=false;
 unsigned staticCount=0,clean=0,propRevision=0;
 bool previousWide=false;
 void prepare(){
  clean=0;
  auto draw=[&](const Batch& b,const u16* data){commands.push_back({b,data});};
 auto& cam=scene.camera;
 cx=cam.eye.x-square::ox;cy=cam.eye.y-square::oy;cz=cam.eye.z;
 dx=cam.forward.x;dy=cam.forward.y;
 C3D_Mtx view;
 float showroomFov=2*atanf(1.f/1.66009f);
 if(fe.screen==Garage::ready&&(book33.active||fe.showParts()||fe.choosing())){
  // Use the same 4:3 focal height and unmodified slot targets as the other ports.
  const auto frame=(book33.active?book33.camera:fe.browser).frame(0,640,480);
  cx=frame.eye.x;cy=-frame.eye.z;cz=frame.eye.y;
  dx=frame.forward.x;dy=-frame.forward.z;
  Mtx_LookAt(&view,FVec3_New(cx,cy,cz),FVec3_New(cx+dx,cy+dy,cz+frame.forward.y),
             FVec3_New(frame.up.x,-frame.up.z,frame.up.y),false);
  showroomFov=2*atanf(1.f/(float(frame.focal_y)*(book33.active?1.f:fe.zoom)));
 }else if(fe.screen==Garage::ready){
  float a=fe.orbit;
  float distance=4.05f;
  float tx=0,ty=0,tz=.72f,raise=.27f,roll=0;
  if(fe.closeup){
   float side=sinf(a)>0?1.f:-1.f;
   bool front=cosf(a)<0;
   unsigned i=front?(side>0?1:0):(side>0?2:3);
   auto pv=models[0].pivots[i];
   tx=pv[1];ty=-pv[0];tz=tunnel.height()+engine.spec.handling.wheels[i].vertical+tunnel.rise+.025f;
   a=side*(1.5707963f-.68f*cosf(a));distance=1.88f;raise=.23f;
  }else{
   // Match the retail opening pose. Ease the off-centre framing out on orbit.
   float weight=max(0.f,1.f-2.f*(1.f-cosf(a-Garage::homeAngle)));
   ty=-.92f*weight;tz+=.139f*weight;distance-=.146f*weight;
   raise-=.363844f*weight;roll=-.11562f*weight;
  }
  dx=cosf(a);dy=sinf(a);
  cx=tx-distance*dx;cy=ty-distance*dy;cz=tz+raise;
  Mtx_LookAt(&view,FVec3_New(cx,cy,cz),FVec3_New(tx,ty,tz),
             FVec3_New(dy*sinf(roll),-dx*sinf(roll),cosf(roll)),false);
 }else{
  Mtx_LookAt(&view,FVec3_New(cx,cy,cz),FVec3_New(cx+dx*10,cy+dy*10,cz+cam.forward.z*10),
             FVec3_New(cam.up.x,cam.up.y,cam.up.z),false);
 }
 // Use the same 640:480 reference gate as the live Switch/Vita renderer.
 // A cutscene supplies its own lens. Keep the screen pixels square.
 float vertical=showroomFov;
 if(fe.screen!=Garage::ready){
  if(scene.lens>0)vertical=scene.lens;
  else{
   static unsigned previous=0;
   static float angle=0;
   unsigned units=cam.fov?cam.fov:11473;
   if(previous!=units){
    angle=float(nfsu::drive_vertical_fov_degrees(units,nfsu::ChaseFovMode::retail_widescreen,400,240)*.017453292519943295);
    previous=units;
   }
   vertical=angle;
  }
 }
 Mtx_PerspTilt(&proj,vertical,400.f/240.f,.22f,backdropBank!=~0u?10000.f:(skyStart.empty()?468.f:CityClip::cameraFar),false);
 Mtx_Multiply(&world,&proj,&view);
 skipped22=0;packUs22=0;
 if(fe.race()&&engine.opening.crowd&&engine.opening.crowd->visible()){
   auto t=svcGetSystemTick();
   float planes[16];
   for(unsigned j=0;j<4;j++){
     const auto& a=world.r[3];const auto& b=world.r[j/2];float sign=j%2?1:-1;
     planes[j*4]=a.x+sign*b.x;planes[j*4+1]=a.y+sign*b.y;planes[j*4+2]=a.z+sign*b.z;
     planes[j*4+3]=a.w+sign*b.w+1.5f;
   }
   skipped22=engine.opening.pack22(square::ox,square::oy,planes);
   packUs22=unsigned((svcGetSystemTick()-t)*1000000ULL/SYSCLOCK_ARM11);
 }
 auto it=upper_bound(snaps.begin(),snaps.end(),scene.distance+4.8f,[](float s,const Snap& x){return s<x.s;});
 edge=(400.f/240.f)*tanf(vertical*.5f);
 if(fe.screen==Garage::ready){valid=false;streamCount=road=0;commands.clear();return;}
 propScene.capture(*engine.session);
 streamProps.capture(*engine.session,world,float(cam.eye.x),float(cam.eye.y));
 const Snap& sn=it==snaps.begin()?snaps.front():it[-1];
 height=scene.n?clamp(cz-float(scene.actors[scene.n-1].state.position.z)+.48f,.9f,3.8f):2.f;
 // Reuse only an identical camera and corridor. Dynamic indices are appended
 // after FrameBegin has fenced the preceding frame. Never write that prefix.
 const StaticKey key{world,cx,cy,cz,dx,dy,float(cam.forward.z),edge,unsigned(&sn-snaps.data()),unsigned(unfiltered)};
#if !defined(BASELINE) && !defined(APRON)
 if(valid&&propRevision==propScene.revision&&!memcmp(&key,&last,offsetof(StaticKey,flags)+sizeof key.flags)){
  paving.written=0;streamCount=staticCount;clean=staticCount&~15u;
#ifdef LAP_METER
  meter.current.flags|=256;
  if(previousWide)meter.current.flags|=16;
#endif
  return;
 }
#endif
 valid=false;
 if(spare)swap(streamed,spare);
 commands.clear();road=0;
 // One index span per visible material within a bank. Immutable input is
 // on SD. Never write indices belonging to an in-flight GPU submission.
 unsigned used=0;
 Batch group{};
 shelf22.start();
 auto flush=[&](){
   if(group.n){auto* data=shelf22.finish(group,streamed);draw(group,data);}
   group.n=0;
 };
 auto collect22=[&](const u16* src,unsigned n,unsigned id,int side){
   if(side<0){shelf22.gather(src,n,streamed+used);return n;}
   shelf22.spill(streamed+used);
   return cityClip.copy(streamed+used,src,n,id,side);
 };
 const float inv=1.f/sqrtf(dx*dx+dy*dy+.00001f);
 ax=dx*inv;ay=dy*inv;
 float pitch=fe.screen==Garage::ready?-.14f:cam.forward.z*inv;
 const float slack=sqrtf(1+edge*edge)+.035f;
 const RoadFrustum planes(world);
 auto outside=[&](const Batch& b,float x,float y,float depth){
  if(depth>=-b.r&&fabsf(x*ay-y*ax)<=edge*depth+slack*b.r+1.7f&&
     fabsf(b.z-cz-pitch*depth)<=.67f*edge*depth+slack*b.r+2.5f)return false;
  return planes.outside(b.x,b.y,b.z,b.r);
 };
 bool forward=false;
 if(!customWorld&&streamed&&fe.screen!=Garage::ready){
  const auto& m=aims[&sn-snaps.data()];
  float xx=cx-m.x,yy=cy-m.y;
  forward=m.dx*ax+m.dy*ay>.84f&&fabsf(xx*m.dy-yy*m.dx)<9.5f&&
    fabsf(cz-m.z)<5.5f&&xx*xx+yy*yy<430.f;
 }
 // Opaque asphalt is not scenery. Frame the complete ground from the
 // current eye even when driving across the circuit or in a shortcut.
 paving.begin();cityClip.begin(world);
 bool ground=streamed!=nullptr;
#ifdef APRON
 if(legacy)ground=false;
#endif
 if(ground){
  const auto& aim=aims[&sn-snaps.data()];
  const bool center=forward&&aim.dx*ax+aim.dy*ay>.934f&&fabsf(cz-aim.z-1.6f)<2.8f;
  const auto& visibleFloor=center?paving.forwardSet(&sn-snaps.data()):paving.visibleSet(cx,cy);
  for(unsigned tile:visibleFloor){
   const auto& b=paving.tiles[tile];
   float x=b.x-cx,y=b.y-cy,depth=x*ax+y*ay;
   if(depth>428+b.r||outside(b,x,y,depth))continue;
   if(depth<85+b.r)paving.nearRoad.push_back({&b});
   const unsigned id=batches.size()+tile;
   int side=cityClip.side(id,b.n);
   if(side==-2)continue;
   const u16* src=paving.order.data()+b.first;
   auto bank=wideUv.select(id,b.bank,src);
   if(group.n&&(bank!=group.bank||b.tex!=group.tex||group.n+b.n>60000))flush();
   if(!group.n){group.bank=bank;group.tex=b.tex;group.first=used;}
   unsigned copied=collect22(src,b.n,id,side);
   used+=copied;group.n+=copied;
  }
  flush();
  road=commands.size();
 }
 unsigned at=&sn-snaps.data();
 bool wide=!forward;
#ifdef LAP_METER
 if(wide)meter.current.flags|=16;

#endif
#ifdef APRON
 if(legacy)wide=false;
#endif
 if(wide&&!sideEyes.empty()&&!aims.empty()){
  auto dist=[&](const auto& a){
   float x=cx-a.x,y=cy-a.y,z=cz-a.z-1.6f;
   return x*x+y*y+5*z*z;
  };
  float nearest=dist(aims[at]);
  if(nearest>16*16)for(unsigned k=0;k<sideEyes.size();k++){
   float e=dist(sideEyes[k]);
   if(e<nearest){nearest=e;at=snaps.size()+k;}
  }
 }
 auto first=wide?wideStart[at]:sn.first;
 auto end=wide?wideStart[at+1]:sn.first+sn.n;
 // Outside the sampled corridor fall back to the complete wide set.
 bool useMask=!turnData.empty()&&wide&&ground&&!unfiltered&&fe.screen!=Garage::ready;
 if(useMask){
  auto covered=[&](const auto& a){
   float x=cx-a.x,y=cy-a.y;
   return x*x+y*y<26*26&&fabsf(cz-a.z-1.65f)<5;
  };
  useMask=at<snaps.size()?covered(aims[at]):covered(sideEyes[at-snaps.size()]);
 }
 // Sky candidates are visible through the near city at one of the
 // neighbouring eyes. They use the same material banks and depth test.
 const unsigned skyAt=skyStart.empty()?0:skyStart[at];
 const unsigned skyCount=skyStart.empty()?0:skyStart[at+1]-skyAt;
 const u8* next=useMask?turnData.data()+turnStart[at]:nullptr;
 unsigned farCursor=skyAt,nearCursor=first;
 for(unsigned n=0;n<end-first+skyCount;n++){
  bool distant=farCursor<skyAt+skyCount&&(!customWorld||nearCursor-first>=(skyBefore[farCursor]&0x7fffu));
  unsigned j=distant?farCursor++:nearCursor++;
  if(forward&&!distant&&!spans[j].n)continue;
  const u8* bits=nullptr;
  if(!distant&&next){
   unsigned code=*next++;
   if(code==1)continue;
   if(code==2){bits=next;next+=(batches[wideIds[j]].n/3+7)/8;}
  }
  unsigned groupId=distant?skyIds[j]:(wide?wideIds[j]:seq[j]);
  if(ground&&paving.surface[groupId])continue;
  if(direction31.active&&direction31.hidden[groupId])continue;
  if(propScene.hidden(groupId))continue;
  const auto& b=batches[groupId];float x=b.x-cx,y=b.y-cy;
  float depth=x*ax+y*ay;
  // Broad translucent skyline panels use the background depth range.
  // Preserve the authored station list. These are absent from the opaque sky table.
  const bool skyline=(b.tex>>texShift)==2&&b.r>200.f&&b.n<=24;
#if defined(TEST32) && defined(OLD_SKY32)
  const bool inNear=distant&&(customWorld||(skyBefore[j]&(wide?1u:2u)));
#else
  const bool inNear=distant&&(skyBefore[j]&(customWorld?0x8000u:wide?1u:2u));
#endif
  if(distant?((inNear&&depth<=428+b.r)||depth>1500+b.r):depth>(skyline?1500.f:428.f)+b.r)continue;
  if(outside(b,x,y,depth))continue;
  if(!streamed||b.n>capacity-used){
   if(hostIndices){fe.failed("Index stream exceeded");return;}
   flush();draw(b,idx);continue;
  }
  Span span=forward&&!distant?spans[j]:Span{~0u,b.n};
  // A partial list has different block indices. Only its parent bound applies.
  // The block bounds for the near meshes use the road scale. A backdrop
  // is already rejected against its original sphere above.
  int side=b.bank==backdropBank?-1:cityClip.side(groupId,span.first==~0u?b.n:0);
  if(side==-2)continue;
  const u16* src=span.first==~0u?idx+b.first:lists.data()+span.first;
  auto bank=span.first==~0u?wideUv.select(groupId,b.bank,src):b.bank;
  if(group.n&&(bank!=group.bank||b.tex!=group.tex||group.n+span.n>60000))flush();
  if(!group.n){group.bank=bank;group.tex=b.tex;group.first=used;}
  if(bits){
   // Compact only fragments of opaque/cutout scenery. Never modify
   // the underlying geometry, the ground or the order of surviving faces.
   unsigned before=used;
   shelf22.spill(streamed+used);used+=cityClip.masked(streamed+used,src,b.n,bits,groupId,side);
   group.n+=used-before;
  }else if(!customWorld&&b.tex==1024+68&&depth>26+b.r&&b.n==96&&span.first==~0u&&span.n==96){
   shelf22.spill(streamed+used);chainLod(streamed+used,src);used+=48;group.n+=48;
  }else{
   unsigned copied=collect22(src,span.n,groupId,side);
   used+=copied;group.n+=copied;
  }
 }
 flush();streamCount=staticCount=used;
 propRevision=propScene.revision;previousWide=wide;last=key;valid=true;

 }
 void submit(){
 C3D_FrameDrawOn(top);
 C3D_AttrInfo* a;
 auto attributes=[&](bool wide){
  a=C3D_GetAttrInfo();AttrInfo_Init(a);
  AttrInfo_AddLoader(a,0,GPU_SHORT,4);
  AttrInfo_AddLoader(a,1,wide?GPU_FLOAT:GPU_SHORT,2);
  AttrInfo_AddLoader(a,2,GPU_UNSIGNED_BYTE,4);
 };
 attributes(false);
 for(int i=0;i<6;i++)C3D_TexEnvInit(C3D_GetTexEnv(i));
 auto e=C3D_GetTexEnv(0);
 C3D_TexEnvSrc(e,C3D_Both,GPU_TEXTURE0,GPU_PRIMARY_COLOR,GPU_PRIMARY_COLOR);
 C3D_TexEnvFunc(e,C3D_Both,GPU_MODULATE);
 C3D_CullFace(GPU_CULL_NONE);
 C3D_DepthTest(true,GPU_GEQUAL,GPU_WRITE_ALL);
 C3D_AlphaTest(true,GPU_GREATER,76);
 C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_ONE,GPU_ZERO,GPU_ONE,GPU_ZERO);
 // All packed positions include a unit W. Decode fixed-point xyz
 // once per matrix rather than multiplying every PICA vertex.
 if(fe.screen==Garage::ready&&!book33.active)tunnel.draw(world);
 C3D_Mtx packedWorld=world;
 for(auto& row:packedWorld.r){row.x/=square::unit;row.y/=square::unit;row.z/=square::unit;}

 u32 lastBank=~0u,lastTex=~0u,pass=~0u,base22=0;
 resident22.hits=0;textureDraw22.hits=0;
 bool allow22=false;
 auto draw=[&](const Batch& b,const u16* data){
  // Replaying a texture-only transition is safe in the interior of the
  // city pass. Always publish the true final state through Citro3D.
  if(allow22&&lastBank==b.bank&&pass==(b.tex>>texShift)&&lastTex!=(b.tex&texMask)&&
     textureDraw22.draw(b.tex&texMask,b.n,data+b.first,base22)){
    ++cost.draws;cost.tris+=b.n/3;lastTex=~0u;return;
  }
  const bool alternate=b.bank==PropScene46::directionBank;
  if(lastBank!=b.bank){
   if(alternate!=(lastBank==PropScene46::directionBank)||
      b.bank==StreamProps46::bank||lastBank==StreamProps46::bank)lastTex=~0u;
   if(b.bank==backdropBank){
    C3D_Mtx distant=world;
    for(auto& r:distant.r){r.x*=.25f;r.y*=.25f;r.z*=.25f;}
    bindStatic(distant);
   }else if(lastBank!=~0u&&lastBank==backdropBank)bindStatic(packedWorld);
   auto buf=C3D_GetBufInfo();BufInfo_Init(buf);
   const bool wide=b.bank==WideUv::bank;
   if(wide!=(lastBank==WideUv::bank))attributes(wide);
   if(alternate)BufInfo_Add(buf,direction31.buffer,16,3,0x210);
   else if(b.bank==StreamProps46::bank)BufInfo_Add(buf,streamProps.vertices,16,3,0x210);
   else if(wide)BufInfo_Add(buf,wideUv.data,20,3,0x210);
   else BufInfo_Add(buf,resident22.address(b.bank,b.n),16,3,0x210);
   base22=buf->base_paddr;
   lastBank=b.bank;
  }
  u32 mode=b.tex>>texShift,t=b.tex&texMask;
  if(mode!=pass){
   C3D_AlphaTest(mode==1,GPU_GREATER,90);
   C3D_DepthTest(true,GPU_GEQUAL,mode<2?GPU_WRITE_ALL:GPU_WRITE_COLOR);
   C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,mode<2?GPU_ONE:GPU_SRC_ALPHA,
      mode<2?GPU_ZERO:(mode==3?GPU_ONE:GPU_ONE_MINUS_SRC_ALPHA),GPU_ONE,GPU_ZERO);
   pass=mode;
  }
  if(lastTex!=t){
#ifdef NFSU_3DS_EDITION
   const bool extra=b.bank==StreamProps46::bank&&t>=tex.size();
   C3D_TexBind(0,extra?&streamProps.images[texMask-t]:alternate?&direction31.images[t]:&tex[t]);lastTex=t;
#else
   const bool extra=b.bank==StreamProps46::bank&&streamProps.extra.data&&t==StreamProps46::extraSlot;
   C3D_TexBind(0,extra?&streamProps.extra:alternate?&direction31.images[t]:&tex[t]);lastTex=t;
#endif
  }
  ++cost.draws;cost.tris+=b.n/3;
  C3D_DrawElements(GPU_TRIANGLES,b.n,C3D_UNSIGNED_SHORT,data+b.first);
 };
  auto drawProps=[&](bool transparent){
   const bool streamedProps=!transparent&&streamProps.live;
   if((!propScene.live&&!direction31.active&&!streamedProps)||fe.screen==Garage::ready)return;
   allow22=false;lastBank=lastTex=pass=~0u;
   if(direction31.active){
    bindStatic(packedWorld);
    const RoadFrustum planes(world);
    for(unsigned i=0;i<direction31.parts.size();++i){
     const Batch& b=direction31.parts[i];
     if((b.bank>=2)!=transparent||propScene.hidden(batches.size()+i))continue;
     if((b.x-cx)*ax+(b.y-cy)*ay>428+b.r||planes.outside(b.x,b.y,b.z,b.r))continue;
     draw(PropScene46::direction(b),direction31.indices);
    }
   }
   if(streamedProps)streamProps.draw(world,packedWorld,draw);
   if(propScene.live)propScene.draw(transparent,world,draw);
   bindStatic(packedWorld);lastBank=lastTex=pass=~0u;
  };
  bool wet=road&&glints.begin(packedWorld,cx,cy,cz,ax,ay,height);
  if(!wet)bindStatic(packedWorld);
  for(unsigned i=0;i<road;i++)draw(commands[i].b,commands[i].data);
  if(lastBank==WideUv::bank){attributes(false);lastBank=~0u;}
  if(wet)glints.end(packedWorld);
#ifdef PROFILE13
 bool census=fe.race()&&engine.frame%120==1; if(census)careerTrace("census %u road=%u static=%u",engine.frame,cost.tris,staticCount/3);
#endif
#ifdef LAP_METER
  meter.cut(0);
#endif
#ifdef WORK_CHECK
 cost.cut[0]=cost.tris;
#endif
  drawProps(false);
  for(unsigned i=road;i<commands.size();i++){
     allow22=i>road+1&&i+1<commands.size();
     draw(commands[i].b,commands[i].data);
  }
#ifdef PROFILE13
 if(census){careerTrace("staticend %u",cost.tris);for(auto& d:commands)if(d.b.n>1200)careerTrace("batch %u %u",d.b.tex,d.b.n/3);}
#endif
  if(lastBank==WideUv::bank)attributes(false);
  if(lastBank!=~0u&&lastBank==backdropBank)bindStatic(packedWorld);
  drawProps(true);
#ifdef LOOP40
  if(fe.race()&&engine.opening.crowd&&engine.opening.crowd->visible()&&!engine.opening.paint.empty()){
   for(int failure=1;failure<=2;failure++){
    audience.fault44=failure;
    if(audience.draw(engine.opening,world)||audience.source||audience.vertices||audience.indices||
       !audience.textures.empty()||engine.opening.paint.empty()){
     fe.failed("Crowd rollback");return;
    }
   }
   audience.fault44=0;careerTrace("fault44 crowd both buffers clean");
  }
#endif
  if(fe.race()&&!audience.draw(engine.opening,world)){fe.failed("Crowd GPU allocation");return;}
#ifdef PROFILE13
 if(census)careerTrace("audienceend %u",cost.tris);
#endif
  if(fe.screen!=Garage::ready)movers.draw(world,packedWorld,cx,cy,ax,ay,edge);
#ifdef PROFILE13
 if(census)careerTrace("motionend %u",cost.tris);
#endif
#ifdef LAP_METER
 meter.cut(1);
#endif
#ifdef WORK_CHECK
 cost.cut[1]=cost.tris;
#endif
 if(streamed&&fe.screen!=Garage::ready){
  // Actor positions have a fixed scale of 32. Restore the actual road
  // matrix even if the last actor was visible but no prop was submitted.
  bindStatic(packedWorld);
  auto buf=C3D_GetBufInfo();BufInfo_Init(buf);
  BufInfo_Add(buf,paving.out,sizeof(Paving::V),3,0x210);
  C3D_AlphaTest(true,GPU_GREATER,0);
  C3D_DepthTest(true,GPU_GEQUAL,GPU_WRITE_COLOR);
  C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_SRC_ALPHA,GPU_ONE_MINUS_SRC_ALPHA,GPU_ONE,GPU_ZERO);
  // Player first, even if a congested scene fills the transient buffer.
  for(unsigned i=scene.n;i>0;--i){
   auto& c=scene.actors[i-1];
   float x=float(c.state.position.x-square::ox)-cx,y=float(c.state.position.y-square::oy)-cy;
   if(c.id>=firstTraffic||x*x+y*y>60*60)continue;
   paving.project(c.state,c.spec,c.anim.braking,!c.id&&models[0].lightKey?&paint[models[0].rimOffset+2]:nullptr,
    !c.id&&models[0].lightKey?light33::color(light33::lookup(116,models[0].lightKey),engine.session->timing().now_ticks*.00025f):0u);
  }
 }
#ifdef LAP_METER
 meter.cut(2);
#endif
#ifdef WORK_CHECK
 cost.cut[2]=cost.tris;
#endif
 a=C3D_GetAttrInfo();AttrInfo_Init(a);
 AttrInfo_AddLoader(a,0,GPU_SHORT,4);
 AttrInfo_AddLoader(a,1,GPU_SHORT,4);
 AttrInfo_AddLoader(a,2,GPU_UNSIGNED_BYTE,4);
 C3D_BindProgram(&roadShader.program);
 C3D_TexBind(1,&paint[0]);
 auto visible=[&](const auto& state){
  if(fe.screen==Garage::ready)return false;
  float x=state.position.x-square::ox-cx,y=state.position.y-square::oy-cy,depth=x*dx+y*dy;
  return depth>-3&&depth<225&&fabsf(x*dy-y*dx)<edge*depth+3.4f;
 };
 for(unsigned i=0;i<scene.n;i++){
  auto& c=scene.actors[i];
  if(!c.id&&fe.screen!=Garage::ready&&scene.camera.pov==2&&!scene.lens&&!engine.session->crash_camera_event())continue;
  if(!c.id||visible(c.state)){
#ifdef LAP_METER
   ++meter.current.visible;
#endif
   vehicle(c.id,c.state,c.spec,c.anim,world,200.f/edge,!c.id&&scene.boosting?10+((c.state.step>>3)&1):0,cx,cy,cz);
#ifdef PROFILE13
 if(census)careerTrace("carend %u %u",c.id,cost.tris);
#endif
  }
 }
#ifdef LAP_METER
 meter.cut(3);
#endif
#ifdef WORK_CHECK
 cost.cut[3]=cost.tris;
#endif
 // Unit 1 remains bound. The HUD and world reset all TEV stages.
 // This ctrulib build reads tex->param on nonzero units even for nullptr.
}
};
static StaticDraws geometry;
static void background(){
 overlay.begin(false);
 if(fe.screen==Garage::ready){
  overlay.rect(0,0,400,240,rgb(13,20,35),rgb(13,20,35),rgb(68,75,98),rgb(68,75,98));
  overlay.colors(0);return;
 }
 overlay.rect(0,0,400,124,rgb(6,10,28),rgb(6,10,28),rgb(67,80,102),rgb(67,80,102));
 overlay.colors(0);
}
#ifdef SCRIPT
static void shot(gfxScreen_t sc,const char* name,int w){
 u16 a,b;u8* rgb=gfxGetFramebuffer(sc,GFX_LEFT,&a,&b);
 if(!rgb||a*b!=w*240){note("unexpected screen",a*b);return;}
 GSPGPU_InvalidateDataCache(rgb,w*240*3);
 vector<u8> scratch(w*240*3);memcpy(scratch.data(),rgb,scratch.size());
 FILE* f=fopen(name,"wb");
 if(f){fwrite(scratch.data(),1,scratch.size(),f);fclose(f);}
}
#endif
static life46::Suspension suspended;
static bool resumed=false;
static void lifecycle(APT_HookType event,void*){
 if(event==APTHOOK_ONEXIT){music.quit=true;return;}
 if(!suspended.change(event))return;
 if(suspended.paused()){
  speech.stop();
  motor.mute();if(music.worker)music.pause(true);
  if(fe.race()&&!paused){fe.pause.open();paused=true;}
  irKeys.reset();raceKeys.reset();shiftLatch=0;budget=0;
 }else{
  if(music.worker)music.pause(false);
  resumed=true;
 }
}
// A fixed course and line-up have a predictable hot set. Upload before the
// first frame, when citro3d texture copies are synchronous. Never evict a
// resource in use by the GPU. Leave VRAM headroom and keep linear fallbacks.
static bool warmTextures(bool cold){
 unsigned bytes=0;
 unsigned leafVRAM=0;
 unsigned ceiling=1536*1024;
 auto promote=[&](C3D_Tex& t){
  if(!t.data)return;
  unsigned size=C3D_TexCalcTotalSize(t.size,t.maxLevel);
  if(!size||size%128||size+bytes>ceiling||vramSpaceFree()<size+640*1024)return;
  C3D_Tex fast{};
  C3D_TexInitParams params{t.width,t.height,t.maxLevel,GPU_TEXCOLOR(t.fmt),GPU_TEX_2D,true};
  if(!C3D_TexInitWithParams(&fast,nullptr,params))return;
  if(R_FAILED(GSPGPU_FlushDataCache(t.data,size))){C3D_TexDelete(&fast);return;}
  // TexUpload only transfers level zero. All levels are contiguous and
  // each occupies a multiple of 128 bytes (smallest image is 8x8).
  if(t.maxLevel)C3D_SyncTextureCopy((u32*)t.data,0,(u32*)fast.data,0,size,8);
  else C3D_TexUpload(&fast,t.data);
  fast.param=t.param;fast.lodParam=t.lodParam;
  if(t.maxLevel)++leafVRAM;
  C3D_TexDelete(&t);t=fast;bytes+=size;
 };
 promote(paint[0]);
 for(unsigned i=1;i<paint.size();++i)if(paint[i].width==512)promote(paint[i]);
 // Free the largest paint allocations before the mip chain upgrade.
 // Otherwise the opening grid silently drops part of the city mip set.
 if(cold&&!(customWorld?detail40():addDetail()))return false;
 vector<unsigned> use;
 if(cold){
  for(auto& t:paving.stamp)promote(t);
  use.resize(tex.size());vector<unsigned> priority;
  for(const auto& b:paving.tiles)use[b.tex]+=b.n;
  for(unsigned i=0;i<use.size();i++)if(use[i])priority.push_back(i);
  sort(priority.begin(),priority.end(),[&](unsigned a,unsigned b){return use[a]>use[b];});
  for(auto i:priority)promote(tex[i]);
 }
 warmMeshes();
 // Frequently visible diffuse paint and wheels share the remaining budget.
 ceiling=3*1024*1024;
 vector<u8> trafficBody(paint.size());
 for(unsigned id=firstTraffic;id<gridCars;++id)for(auto& b:models[id].draws)
  if(b.bank==16)trafficBody[b.tex%1024]=1;
 for(unsigned i=1;i<paint.size();++i)
  if(paint[i].width!=512&&!trafficBody[i])promote(paint[i]);
 if(cold){
  vector<u8> alpha(tex.size());
  for(auto& b:batches)if((b.tex>>texShift)==1)alpha[b.tex&texMask]=1;
  for(unsigned i=0;i<tex.size();i++)if(alpha[i]&&!use[i])promote(tex[i]);
 }
 for(unsigned i=1;i<paint.size();++i)if(trafficBody[i])promote(paint[i]);
 note("mips in VRAM",leafVRAM);
 note("resident VRAM",bytes);note("VRAM free",vramSpaceFree());return true;
}
#include "route31.h"
static bool selectGrid(const string& requested){
 engine.m3=campaign.profile.using_m3();
 if(engine.m3!=(requested=="M3GTR"))return false;
 const string player=engine.m3?nfsu::kM3Carrier:requested;
 if(!road28::mount())return false;
 if(none_of(campaign.catalog.cars().begin(),campaign.catalog.cars().end(),
    [&](auto& c){return c.name==player;}))return false;
 playerName=player;
 raceNumber=campaign.profile.page==Campaign::Page::intro?0u:campaign.profile.selected_event;
 roundNumber=campaign.profile.tournament.round;
 const auto* slot=league::find(raceNumber,roundNumber);
 if(!slot)return false;
 engine.roundIndex=roundNumber;
 const auto gridKey=slot->grid;
 roadKey=slot->road;
 firstTraffic=slot->racers;
 string roads="ug28:/";
 roadDir=roads+to_string(roadKey==3?30:roadKey)+"/";
 customWorld=roadKey!=1;
 audioDir=raceNumber?"romfs:/grids/1/"+player+"/":"romfs:/";
 // The packed grid supplies only common scenery, traffic and opponents.
 // Load the human body, camera, engine and performance by actual model.
 const bool shared=raceNumber&&square::fleetPlayer(player);
 const string gridCar=shared?"MIATA":player;
 const string first=shared?"romfs:/grids/1/"+gridCar+"/":audioDir;
 activeGrid=raceNumber>=2?roads+to_string(gridKey)+"/"+gridCar+"/":first;
 visualDir=activeGrid;
 square::origin(raceNumber,roundNumber);if(roadKey==62)square::unit=16;
 FILE* field=fopen((activeGrid+"field.bin").c_str(),"rb");
 if(!field)return false;
 unsigned traffic=0;
 bool ok=square::Field::header<false>(field,traffic);
 fclose(field);if(!ok)return false;
 if(firstTraffic<1||firstTraffic>4||traffic>nfsu::kRaceTrafficCapacity)return false;
 gridCars=firstTraffic+traffic;
 if(gridCars==1)visualDir=first;
 note(playerName.c_str(),raceNumber);
 return true;
}
static bool initEngine(){
 nfsu::handheldDriftGc=fe.gcChoice;
 engine.manual=fe.manualGrid;
 engine.quickRace=campaign.catalog.free_drive();
 engine.driverName=campaign.catalog.free_drive()?string{}:campaign.profile.name;
 engine.carriedUnlocks=!campaign.catalog.free_drive()&&bool(campaign.profile.carried_unlocks);
 engine.deferFirstStep=true;engine.stream=&gridStream;
 engine.difficulty=raceNumber?campaign.profile.difficulty:1;
 engine.tune=raceNumber?nfsu::career_performance_levels(campaign.catalog,campaign.profile):nfsu::VehicleUpgradeLevels{};
 motor.fx.tyreUpgrade=engine.tune.tyres;
 motor.fx.nosUpgrade=engine.tune.nitrous;
 const auto scenery=raceNumber>=2?activeGrid+"world.bin":string("sdmc:/3ds/SquareData/v2/world.bin");
 return engine.init(activeGrid,raceNumber,playerName,"romfs:/",scenery.c_str())&&
        (engine.drift()?gridCars==1:engine.bank.size()+1+engine.grid.racers.size()==gridCars&&engine.grid.traffic.size()<=engine.trafficMesh.size());
}
#include "switch_grid.h"
#ifdef SCRIPT
#include "trace.h"
#endif
static int playPending(bool confirmed=false){
 auto name=campaign.catalog.pending_movie(campaign.profile,confirmed);
 if(name.empty())return 0;
 careerTrace("pending %s",name.c_str());
 int rc=careerMovie(name);
 if(rc)return rc;
 return campaign.acknowledge(name,confirmed)?0:5;
}
// Construct only after C3D_Init. Every later return and exception goes through
// the same teardown. Non-GPU owners tolerate partial initialization.
struct CareerResources {
 life46::Hook events;
 bool closed=false;
 void close(){
  if(closed)return;
  closed=true;
  events.reset();
  solver.close();
  load26::page.close();
  clicks.release();speech.stop();
  motor.stop();music.stop();
  life46::finishGpu();top=bot=nullptr;
  book33.clear();fe.close();overlay.close();
  audience.clear();movers.release();tunnel.release();releaseWorld();freeCars();dropPreviews();
 }
 ~CareerResources(){close();}
};
int enterCareer(nfsu::CareerCatalog&& rules,nfsu::CareerProfile&& p,const std::filesystem::path& file){
#ifdef FLEET_TEST35
 auto start35=p;
 {
  string message;
  if(!nfsu::load_career("sdmc:/3ds/TestFleet35/CIVIC",rules,p,message))throw runtime_error(message);
  if(p.car!="CIVIC"||start35.page!=Campaign::Page::briefing||start35.selected_event!=2)throw runtime_error("fixture35");
  p.page=Campaign::Page::garage;
 }
#endif
#ifdef PAINT_TEST33
 {
  string message;
  if(!nfsu::load_career("sdmc:/3ds/TestPaint33/MIATA",rules,p,message))throw runtime_error(message);
  p.page=Campaign::Page::garage;
 }
#endif
#ifdef HUB_TEST40
 string fixtureError;
 if(!nfsu::load_career("sdmc:/3ds/TestFleet35/CIVIC",rules,p,fixtureError))throw runtime_error(fixtureError);
 p.page=Campaign::Page::menu;
 campaign.attach(std::move(rules),std::move(p),"sdmc:/3ds/TestFleet35/HUB44");
#else
 campaign.attach(std::move(rules),std::move(p),file);
#endif
#ifdef FLEET_TEST35
 campaign.base="sdmc:/3ds/TestFleet35/CHECK";
#endif
 fe.manualChoice=options33.manual;fe.metric=options33.metric;fe.visible=options33.hud;
 fe.gcChoice=options33.cube;glints.enabled=options33.wet;
#ifdef SCRIPT
 SequenceTest test;
 const auto before=campaign.profile.page;
#endif
 if(!campaign.catalog.free_drive())if(int rc=playPending())return rc;
#ifdef SCRIPT
 if(before!=campaign.profile.page&&test.pauseAt(unsigned(campaign.profile.page)))return 0;
#endif
 if(gfxGetScreenFormat(GFX_BOTTOM)!=GSP_BGR8_OES||gfxGetScreenFormat(GFX_TOP)!=GSP_BGR8_OES)return 2;
 careerTrace("displays BGR8");
 load26::Close releaseLoading;
 if(campaign.profile.page==Campaign::Page::intro)load26::page.open("prologue",load26::tips.prologue());
 else load26::page.open("resume",0);
 gfxSet3D(false);boot(1);osSetSpeedupEnable(true);boot(2);boot(3);
 note("start",osGetTime()%1000000);
 // The screen target helpers use C3D directly. All draws use game buffers.
 if(!C3D_Init(0x90000))return 1;
 CareerResources resources;
 boot(4);top=C2D_CreateScreenTarget(GFX_TOP,GFX_LEFT);
 bot=C2D_CreateScreenTarget(GFX_BOTTOM,GFX_LEFT);
 if(!top||!bot||!worldShader.load(static_shader,static_shader_size)||
    !roadShader.load(road_shader,road_shader_size))return 2;
 staticMatrix=shaderInstanceGetUniformLocation(worldShader.program.vertexShader,"transform");
 if(staticMatrix<0)return 2;
 mvp=shaderInstanceGetUniformLocation(roadShader.program.vertexShader,"transform");
 lightScroll=shaderInstanceGetUniformLocation(roadShader.program.vertexShader,"scroll");
 note("mvp",mvp);
 Mtx_PerspTilt(&proj,56*3.14159265f/180.f,400.f/240.f,.22f,CityClip::cameraFar,false);
 if(mvp<0||lightScroll<0||(!campaign.catalog.free_drive()&&!speech.reserve())||!fe.load()||(!fe.startNow&&!overlay.init())){
  careerTrace("load failed %s %s",engine.error.c_str(),campaign.error.c_str());note("load failed",loaded);note(engine.error.c_str(),-1);boot(99);
  if(!campaign.error.empty())throw runtime_error(campaign.error);
  throw runtime_error("Career load failed. Check SquareData/v2 and ug-launch.log");
 }

 note("free",linearSpaceFree());boot(16);if(!fe.startNow)load26::page.close();
 careerTrace("menu sound ready=%d",int(clicks.load()));
 music.requested=playlist40.menu;
 bool audioLive=music.start();
 note("audio core1",music.systemAudio);
 outputReady=audioLive||ensureOutput(music);
 note("music",int(audioLive));note("csnd",music.legacy);
 geometry.commands.reserve(1024);
#ifdef LAP_METER
 meter.open();
#endif
 solver.init();cost.parallel=solver.worker!=nullptr;
 suspended={};resumed=false;
 resources.events.attach(lifecycle,nullptr);
 stats=false;int diagFrames=0;u64 prev=svcGetSystemTick(),last=prev;int framesInWindow=0;
#ifdef SCRIPT
 life46::CommandPeak usage46;
#endif
 unsigned priorDrive=0;
 RaceCarry carry;
 while(aptMainLoop()){
#if !defined(SCRIPT) || defined(LIVE_HID)
  if(fe.race()&&!paused&&!resumed){
   const auto elapsed=(svcGetSystemTick()-prev)*1000000000ULL/SYSCLOCK_ARM11;
   const auto wait=nfsu::RaceLiveClock::wait_ns(elapsed);
   if(wait)svcSleepThread(wait);
  }
#endif
  hidScanInput();unsigned down=hidKeysDown();
  u64 tick=svcGetSystemTick();
  const u64 frameGap=tick-prev;
  [[maybe_unused]] float dt=clamp(frameGap/float(SYSCLOCK_ARM11),0.f,fe.race()?.2f:.067f);prev=tick;
  const bool restored=resumed;
  if(restored){
   resumed=false;down=0;dt=0;last=tick;framesInWindow=0;
  }
  ++framesInWindow;
  if(tick-last>SYSCLOCK_ARM11){
   rate=min(99,int(framesInWindow*(double)SYSCLOCK_ARM11/(tick-last)+.5));
   note("fps",rate);last=tick;framesInWindow=0;
  }
  circlePosition pad{};hidCircleRead(&pad);
  unsigned held=hidKeysHeld();
  const bool driving=fe.race()&&!paused&&!restored;
  unsigned tapped=0;
#if (!defined(SCRIPT) || defined(LIVE_HID)) && !defined(LAP_METER)
  if(driving){
   // PAD starts at word 10, IRRST at word 6. They have independent cursors.
   constexpr unsigned shoulders=KEY_ZL|KEY_ZR;
   tapped=raceKeys.recover(hidSharedMem,held,10,RaceKeys::recoverable&~shoulders);
   tapped|=irKeys.recover(irrstSharedMem,held,6,shoulders);
  }else irKeys.reset();
#endif
#ifdef LAP_METER
  if(down&KEY_START){meter.reason=3;break;}
  if(fe.race()&&engine.complete){meter.reason=2;break;}
  down=held=0;pad.dx=0;
#endif
#ifdef SCRIPT
#if defined(QUICK_TEST40)||defined(CUSTOM_TEST40)||defined(HUB_TEST40)
  #include "qa40.inc"
#elif defined(LIVE_HID)
  if(!fe.race()){
    held=down=0;pad.dx=0;
    try{down=test.keys(dt);}catch(const exception& err){fe.failed(err.what());break;}
  }else{
    if(test.screen!=int(fe.screen)){
        test.screen=int(fe.screen);test.page=int(campaign.profile.page);test.steps=0;
    }
    ++test.steps;
#ifdef DRIFT_LAPS
    if(!engine.drift()||automatic||test.steps>10500){fe.failed("Unexpected drift state");break;}
    static bool accelerating=false;
    auto& session=*engine.session;
    auto sample=eventPilot.sample(session);
    int axis=sample.pads[0].axes[0];
    float target=nfsu::drive_axis_value(nfsu::DriveAxisCalibration{},axis);
    unsigned keys=0;
    pad.dx=target==0?0:(target>0?1:-1)*int(round(23+78*abs(target)));
    if(!race_car_held(session.timing())){
        float speed=session.car().owner_speeds.magnitude;
        if(speed<12.2f)accelerating=true;
        if(speed>13.8f)accelerating=false;
        if(accelerating)keys|=KEY_R;
        if(speed>14.5f)keys|=KEY_L;
    }
    down=keys&~priorDrive;held=keys;tapped=0;dt=.033333f;
#endif
  }
#else
  held=0;pad.dx=0;
  #ifdef FLEET_TEST35
  static unsigned tick35=0,seen35=0;static bool exchanged35=false;
  if(!exchanged35){
   down=0;dt=1.f/30;
   ++tick35;
   if(tick35>650)throw runtime_error("exchange timeout");
   auto& g=fe.parts;
   if(campaign.profile.car=="RX7"){
    if(tick35%5==0){
     Campaign::Profile saved;
     if(!nfsu::load_career(campaign.base,campaign.catalog,saved,campaign.error)||saved.car!="RX7"||
        saved.ride.installed!=campaign.profile.ride.installed||saved.bank!=campaign.profile.bank||
        saved.ride.performance!=campaign.profile.ride.performance)throw runtime_error("trade reload");
     careerTrace("trade35 saved %s bank=%u rim=%u",saved.car.c_str(),unsigned(saved.bank),unsigned(saved.ride.installed[17]));
     start35.car=saved.car;start35.ride=saved.ride;
     campaign.publish(std::move(start35));exchanged35=true;fe.entered=-1;fe.reflect();
    }
   }else if(tick35>10&&tick35%5==0){
    if(g.page()==nfsu::GaragePage::root){
     down=g.entries().at(g.selected()).value==2?KEY_A:KEY_DRIGHT;
    }else if(g.page()==nfsu::GaragePage::trade_in){
     if(g.entries().size()!=19)throw runtime_error("short list");
     if(seen35<19){
      if(!fe.supported||playerName!=g.entries().at(g.selected()).name)throw runtime_error("preview mismatch");
      string name="sdmc:/ug-car-"+playerName+".bgr";
      shot(GFX_TOP,name.c_str(),400);careerTrace("trade35 shown %s free=%u",playerName.c_str(),linearSpaceFree());
      ++seen35;if(seen35<19)down=KEY_DRIGHT;
     }else if(g.entries().at(g.selected()).name=="RX7")down=KEY_A;
     else down=KEY_DLEFT;
    }
   }
  }else{
   down=test.keys(dt);
   if(fe.screen==Garage::result&&test.steps>=8)break;
  }
  #elif defined(PAINT_TEST33)
  {
   static unsigned turn=0;
   down=0;dt=.03333f;
   ++turn;
   using Page=nfsu::GaragePage;
   if(turn>10&&fe.showParts()&&fe.parts.page()!=Page::colors){
    auto& g=fe.parts;
    auto target=g.page()==Page::root?0:g.page()==Page::visual?3:turn<100?37:39;
    if(g.entries().empty())throw runtime_error("empty shop");
    if(g.entries().at(g.selected()).value==unsigned(target))down=KEY_A;
    else g.move(1);
   }
   if(turn==80||turn==97||turn==175){
    string name="sdmc:/ug-color-"+to_string(turn)+".bgr";
    shot(GFX_TOP,name.c_str(),400);careerTrace("paint33 %u slot=%u",turn,closePart33());
   }
   if(turn==81||turn==84||turn==87)down=KEY_DRIGHT;
   if(turn==100)down=KEY_B;
   if(turn==181)break;
  }
  #else
  #ifdef BOOK_TEST33
  if(fe.screen==Garage::ready&&fe.careerMenu()&&campaign.profile.page==Campaign::Page::menu){
   auto& p=campaign.profile;
   p.magazine_covers.clear();
   for(unsigned i=0;i<27;++i){
    nfsu::CareerMagazine item;item.index=i;item.seed=i;item.car=p.car;
    item.installed=p.ride.installed;item.seen=true;
    p.magazine_covers.push_back(item);
   }
   if(!campaign.catalog.enter_magazine_album(p,campaign.error)){fe.failed(campaign.error);break;}
   fe.press.reset(p);
  }
  if(fe.magazines()&&fe.press.album()){
   static unsigned pass=0;
   if(pass&&!(pass%6)){
    unsigned i=pass/6-1;
    string file="sdmc:/ug-book-"+to_string(i)+".bgr";
    shot(GFX_TOP,file.c_str(),400);
    careerTrace("book %u active=%u",i,unsigned(book33.active&&book33.index==i&&fe.snapshot()));
   }
   if(pass>=27*6)break;
   if(!(pass%6)){
    fe.press.reset(campaign.profile);
    for(unsigned j=0;j<pass/12;++j)fe.press.move_vertical(1);
    if((pass/6)%2)fe.press.move(1);
    down=KEY_A;
   }else down=0;
   ++pass;
   test.steps=pass;
  }else
  #endif
  {
   try{down=test.keys(dt);}catch(const exception& err){fe.failed(err.what());break;}
   #ifdef TEST32
   if(fe.magazines()&&test.steps%8==0)down=test.steps>25?KEY_B:KEY_A;
   static unsigned returns=0;
   if((fe.careerMenu()||fe.choosing())&&test.steps==8)down=returns++==0?KEY_B:KEY_START;
   #endif
  }
#endif
#ifdef TEST32
  if(fe.race())dt=1.f/30;
#endif
#ifdef PEDAL_TEST
#ifdef PULSE
  if(fe.race()){
   auto i=engine.frame-1;
#ifdef SLIDE
   static constexpr int turn[]={650,690,730,760},hand[]={0,12,28};
   const int start=turn[sweep/6],length=hand[sweep%3],axis=(sweep/3)%2?148:-148;
   int j=int(i)-start;
   held=KEY_R;
   if(j>=6&&j<6+length)held|=(sweep%2?KEY_DUP:KEY_Y);
   pad.dx=j<0?0:j<50?axis:j<74?-axis/2:0;
   int steps=i<620?32:((i/2)%3?2:4);
   for(int next:{start,start+6,start+6+length,start+50,start+74,1050})if(int(i)<next)steps=min(steps,next-int(i));
   dt=steps/60.f;
#else
   unsigned launch=engine.drift()?570:300;
   static bool cycle=bool(ifstream("sdmc:/ug-cycle.flag"));
   if(cycle&&(i==780||i==840||i==870))raceKeys.view=true;
   held=i<launch?0u:i<launch+90?u32(KEY_R):i<launch+120?0u:i<launch+240?u32(KEY_A):i<launch+270?u32(KEY_L):u32(KEY_R);
#endif
  }
#else
  if(fe.race())held=KEY_R;
#endif
#endif
#endif
#ifdef DRIFT_LAPS
  if(!fe.race()&&test.steps>1800){fe.failed("automation timeout");break;}
#else
  if(test.steps>12000){fe.failed("automation timeout");break;}
#endif
  auto oldPage=campaign.profile.page;
#endif
  if(!fe.updateVoice())break;
  if(down&KEY_SELECT)glints.enabled=!glints.enabled;
  const bool ui=!fe.race()||paused||(down&KEY_START);
  const bool confirmBefore=fe.confirming||fe.parts.confirming()||fe.parts.dialog()!=nfsu::GarageDialog::none;
  const bool stickNext=pad.dx>80&&!fe.wasRight,stickPrev=pad.dx<-80&&!fe.wasLeft;
  if(!fe.handle(down,held,pad.dx,dt)){
#ifdef SCRIPT
   if(!fe.careerMenu()&&fe.exitCode!=9)fe.failed("Unexpected end of test");
#endif
   break;
  }
#ifdef SCRIPT
  if(oldPage!=campaign.profile.page&&test.pauseAt(unsigned(campaign.profile.page)))break;
#endif
  if(ui){
   const bool opened=!confirmBefore&&(fe.confirming||fe.parts.confirming()||fe.parts.dialog()!=nfsu::GarageDialog::none);
   int cue=opened?6:(down&KEY_B)?3:(down&(KEY_A|KEY_X|KEY_START))?2:(down&KEY_DUP)?0:(down&KEY_DDOWN)?1:
      (stickPrev||(down&KEY_DLEFT))?4:(stickNext||(down&KEY_DRIGHT))?5:-1;
   clicks.emit(cue);
  }
  if(!campaign.catalog.free_drive()&&fe.screen==Garage::ready&&!campaign.catalog.pending_movie(campaign.profile,fe.movieConfirmed).empty()){
   if(!fenceGrid()){fe.failed("Movie fence");break;}
   clicks.stop();speech.stop();motor.stop();motor.~MotorSound();new(&motor) square::MotorSound();
   playlist40.choose(music.requested,false);music.stop();music.~Player();new(&music) square::Player();
   // Avoid leaving a stale HUD or an old price under a fullscreen clip.
   if(!life46::waitDisplay(GFX_BOTTOM)){fe.exitCode=8;break;}
   auto* back=gfxGetFramebuffer(GFX_BOTTOM,GFX_LEFT,nullptr,nullptr);
   memset(back,0,320*240*3);
   GSPGPU_FlushDataCache(back,320*240*3);gfxScreenSwapBuffers(GFX_BOTTOM,false);gspWaitForVBlank();
   if(int rc=playPending(fe.movieConfirmed)){fe.exitCode=rc;break;}
   if(fe.movieConfirmed){fe.movieConfirmed=false;fe.startNow=true;}
#ifdef SCRIPT
   if(test.pauseAt(unsigned(campaign.profile.page)))break;
#endif
   music.requested=playlist40.menu;
   audioLive=music.start();
   outputReady=audioLive||ensureOutput(music);
   prev=last=svcGetSystemTick();budget=dt=0;
  }
  if(fe.screen==Garage::ready&&!fe.onMap()&&!fe.briefing()&&!fe.startNow&&
      (!showcase||playerName!=fe.previewCar())){
   if(!showCar(fe.previewCar())){fe.failed("Preview unavailable");break;}
  }
  if(!book33.select(fe.screen==Garage::ready?fe.snapshot():nullptr)){fe.failed("Cover fence");break;}
  if(showcase&&fe.screen==Garage::ready&&!applyLook()){fe.failed("Preview material");break;}
  if(resourceChanged){
   resourceChanged=false;diagFrames=0;cost.resetWindow();prev=last=svcGetSystemTick();
   dt=0;framesInWindow=0;
  }
  if(!fe.updateVoice())break;
  if(fe.screen==Garage::ready)streamCount=0;
  cost.mark(0);
  const bool mapView=fe.screen==Garage::ready&&(fe.onMap()||fe.briefing());
  // Consume menu confirm and retry through release without losing a
  // deliberate R/L launch. Never feed a transition sample to the pilot.
  carry.filter(driving&&fe.race()&&!paused,held,down,tapped,raceKeys);
  if(driving&&fe.race()&&!paused){
   if(engine.drag()||engine.manual)raceKeys.shiftsFrom(engine.drag()?raceKeys:irKeys,down,engine.drag());
   raceKeys.collect(down|tapped|((held&RaceKeys::pedals)&~priorDrive),held,engine.drag());
   priorDrive=held;
  }else{
   raceKeys.reset();irKeys.reset();shiftLatch=0;priorDrive=0;
   if(fe.race()&&!driving)dt=0;
  }
  if(driving&&fe.race()&&!paused&&(down&KEY_A))engine.session->skip_start_cinematic();
#ifdef LIVE_TIMES33
  static unsigned times[5]{};
  if(fe.race()&&!paused&&dt>0){
   auto raw=min(.2f,frameGap/float(SYSCLOCK_ARM11));
   if(fabs(raw-dt)>.000001f){fe.failed("Live delta override");break;}
   unsigned bucket=dt<.02f?0:dt<.03f?1:dt<.04f?2:dt<.06f?3:4;
   ++times[bucket];
  }
#endif
  // Simulate while the GPU draws the previous frame. Capture camera, HUD and
  // sound from the same completed step as the car being presented.
#ifdef LAP_METER
#ifdef CORNER_METER
  // Keep the first eleven seconds of the normal race in the trace.
  // Then compare two render paths from identical cameras (21 frames each).
  static unsigned angleFrame=0;
  bool fixedView=fe.race()&&engine.frame>=660;
  if(fixedView)look(70+6*min(31u,angleFrame/21));
#endif
  if(fe.race())meter.enter(diagFrames?tick:prev);
#ifdef CORNER_METER
  if(fixedView){
   meter.current.flags|=64|(unfiltered?128:0)|(angleFrame/42)<<8;
   ++angleFrame;
  }
#endif
#endif
#ifdef APRON
  glints.enabled=false;
  if(frames>=70)look(frames);
#endif
  cost.mark(1);
#ifdef ALL_VIEWS33
  #include "views33.inc"
#endif
  solver.launch(dt,held,pad.dx);
  if(diagFrames==0&&fe.race())note("stage",17);
  cost.mark(2);
  static u64 submitted=0;
  // The previous display list is independent of the next simulation step.
  // In single-buffer mode we have to wait before preparing any geometry.
  // With a spare, never stall CPU preparation waiting for the GPU here.
  auto clearAndStart=[&](){
   C3D_RenderTargetClear(top,C3D_CLEAR_ALL,0x182138ff,0);
   C3D_RenderTargetClear(bot,C3D_CLEAR_ALL,0x081323ff,0);
   overlay.used=0;
   if(book33.active)book33.draw(0);else if(!mapView)background();
  };
  bool early=svcGetSystemTick()-submitted<SYSCLOCK_ARM11/62;
  life46::Frame frame46;
  bool started=false;
  bool syncRequested=solver.busy&&!mapView&&early;
  if(solver.busy&&!mapView){
   // Keep the original vblank cadence. If the display is still busy at
   // vblank, prepare the spare before waiting again, without a second sync.
   started=frame46.begin((spare?C3D_FRAME_NONBLOCK:0)|(early?C3D_FRAME_SYNCDRAW:0));
   if(started){
    submitted=svcGetSystemTick();
    clearAndStart();++cost.scheduled;
   }
  }
  cost.parallelEnd=svcGetSystemTick();
  solver.join();cost.joined=svcGetSystemTick();
  if(!solver.good){
   fe.failed(solver.threw?"Solver exception":engine.error);break;
  }
  const bool autoDrive=automatic;
  if(!mapView)scene.capture();
  motor.update(engine,fe.race()&&!paused);
  if(!mapView&&spare)geometry.prepare();
  if(fe.exitCode)break;
#ifdef LAP_METER
  if(fe.race())meter.prepared();
#endif
  cost.built=svcGetSystemTick();
  if(!started){
   early=!syncRequested&&svcGetSystemTick()-submitted<SYSCLOCK_ARM11/62;
   if(!frame46.begin(early?C3D_FRAME_SYNCDRAW:0)){fe.failed("Frame fence");break;}
   submitted=svcGetSystemTick();
  }
  cost.mark(3);
  if(diagFrames){cost.gpuSum+=C3D_GetDrawingTime();++cost.gpuFrames;}
#ifdef LAP_METER
  if(fe.race())meter.begin(submitted,early,C3D_GetDrawingTime());
#endif
  if(!started)clearAndStart();
  if(!mapView&&!spare)geometry.prepare();
  if(!fe.race())audience.clear();
  if(!mapView&&!fe.exitCode)geometry.submit();
  if(fe.exitCode)break;
  if(book33.active)book33.draw(1);
  cost.mark(4);
#ifndef APRON
  if(fe.race()&&!engine.session->start_cinematic())overlay.race(fe.visible||fe.finishing);
#endif
  fe.display(scene.distance,autoDrive);
#ifdef SCRIPT
  // Include actors and HUD, which the city view probe does not submit.
  usage46.sample();
#endif
  cost.mark(5);
  // The first frame publishes every immutable asset, including all materials
  // that will only come into view later. Glints flush their texture on update.
  // Fall back to citro3d's whole heap flush on any maintenance error.
  shelf22.fence();bool ranges=shelf22.publish()&&diagFrames&&audience.ranges&&(fe.screen==Garage::ready||paving.publish())&&(streamCount<=geometry.clean||
    R_SUCCEEDED(GSPGPU_FlushDataCache(streamed+geometry.clean,(streamCount-geometry.clean)*sizeof(u16))))&&
       R_SUCCEEDED(GSPGPU_FlushDataCache(overlay.vertices,overlay.used*sizeof(Overlay::V)));
  frame46.end(ranges?GX_CMDLIST_FLUSH:0);cost.mark(6);

#ifdef PEDAL_TEST
#ifdef LIVE_HID
  if(fe.race()&&dt>0){
   const auto& s=*engine.session;
   const auto& c=s.car();const auto& m=s.telemetry().model;auto& w=s.style().item(0);
   careerTrace("hid %u %u %u %d %u %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d",engine.frame,
    unsigned(dt*1000000.+.5),held,int(pad.dx),down,int(s.timing().stage),int(m.throttle*100+.5),int(m.brake*100+.5),
    int(m.handbrake),int(c.engine_rpm+.5),int(c.gear),int(c.owner_speeds.magnitude*360+.5),
    int(c.position.x*1000),int(c.position.y*1000),int(c.owner_slip_angle*10000),
    int(s.steering_result().angle),int(w.phase),int(w.points),int(w.total),int(automatic));
#ifdef DRIFT_LAPS
   static int oldLap=-2;
   if(oldLap!=s.progress().lap){
     oldLap=s.progress().lap;
     careerTrace("drift lap %d total %d position %u",oldLap,int(w.total),s.player_position());
   }
#else
   if(s.timing().go_valid&&s.timing().race_ticks>32000)break;
#endif
  }
#else
  if(fe.race()&&(engine.frame%30==1||engine.frame>=1051)){
   auto& s=*engine.session;
   careerTrace("pedal event=%u i=%u stage=%d kph100=%d rpm=%d gear=%d gas=%d brake=%d",raceNumber,engine.frame-1,int(s.timing().stage),
     int(s.car().owner_speeds.magnitude*360+.5),int(s.car().engine_rpm+.5),int(s.car().gear),
     int(s.telemetry().model.throttle*100+.5),int(s.telemetry().model.brake*100+.5));
#ifdef PULSE
   careerTrace("mesh %u %u %u %u %u %u",unsigned(engine.frame-1),unsigned(s.camera().pov),cost.draws,cost.tris,unsigned(streamCount),unsigned(turnData.size()));
   if(automatic)throw runtime_error("pilot armed in pedal test");
#ifdef SLIDE
   if(engine.frame>=1051){
    if(++sweep>=24)break;
    driveLog.flush();
    if(!fe.startRace(false,true))throw runtime_error("cannot reset slide");
    priorDrive=0;test.steps=0;
   }
#else
   if(engine.frame>=901)break;
#endif
#else
   if(engine.frame>=601)break;
#endif
  }
#endif
#endif
#ifdef LAP_METER
  if(fe.race()&&meter.finish(solver.elapsed,ranges))break;
#ifdef CORNER_METER
  if(angleFrame>32*21){meter.reason=6;break;}
#endif
#endif
#ifndef LAP_METER
  if(!fe.race()||paused){if(driveLog.count)driveLog.flush();}
  else if(options33.log&&dt>0&&diagFrames)driveLog.sample(frameGap,held,solver.elapsed,C3D_GetDrawingTime(),pad.dx);
#endif
#ifdef WORK_CHECK
  if(fe.race()&&geometry.clean)careerTrace("reuse %u",geometry.clean);
  if(fe.race())careerTrace("work %u %d %u %u %u %u %u %u %u",raceNumber,test.steps,unsigned(engine.frame),cost.draws,
   cost.cut[0],cost.cut[1]-cost.cut[0],cost.cut[2]-cost.cut[1],cost.cut[3]-cost.cut[2],streamCount);
#endif
  cost.finish(solver.elapsed);
  if(diagFrames<60)++diagFrames;
#ifdef SCRIPT
#ifdef TEST32
  if(fe.race()&&test.steps==12){
   careerTrace("probe32 event=%u frame=%u",raceNumber,unsigned(engine.frame));
#ifndef LIVE_TIMES33
   shot(GFX_TOP,"sdmc:/ug-first.bgr",400);
#endif
  }
  if(fe.race()&&test.steps&&!(test.steps%300)){
#ifndef LIVE_TIMES33
   auto filename="sdmc:/ug-view-"+to_string(test.steps)+".bgr";
   shot(GFX_TOP,filename.c_str(),400);
#endif
   careerTrace("probe32 drove event=%u frame=%u kmh=%d",raceNumber,unsigned(engine.frame),int(engine.session->car().owner_speeds.magnitude*3.6));
  }
  if(fe.screen==Garage::result&&test.steps==5){
#ifdef LIVE_TIMES33
   careerTrace("times33 20=%u 30=%u 40=%u 60=%u over=%u",times[0],times[1],times[2],times[3],times[4]);
#endif
   shot(GFX_TOP,"sdmc:/ug-class.bgr",400);
   careerTrace("probe32 classified=%d won=%d",int(engine.session->timing().racers[0].finish_valid),int(engine.session->player_won()));
  }
#else
  test.capture();
#endif
#ifdef DRIFT_LAPS
  if(fe.screen==Garage::result&&test.steps==8)break;
#endif
#endif
 }
 options33.manual=fe.manualChoice;options33.wet=glints.enabled;options33.cube=fe.gcChoice;
 if(!options33.save())careerTrace("options write failed");
 playlist40.choose(music.requested,false);
 driveLog.flush();
#ifdef SCRIPT
 careerTrace("cmd46 drive pre-end words=%u capacity=%u",usage46.words,usage46.capacity);
#endif
#ifdef FX_CHECK
 for(int i=0;i<4;i++)note("fx peak",motor.fx.peak[i]);
#endif
 note("underruns",music.underruns.load());
 note("engine underruns",motor.underruns);
 note("peak",motor.peak);note("blocks",motor.blocks);
 resources.close();note("music stopped",music.submitted.load());
#ifdef LAP_METER
 meter.report();
#endif
 const int result=fe.exitCode;
 if(result==9){
  // All GPU commands have drained and worker threads are joined. Only now
  // can pointers and one-shot thread flags be reset for the next dispatch.
  auto fresh=[](auto& x){
   using T=std::remove_reference_t<decltype(x)>;
   x.~T();new(&x) T();
  };
  fresh(solver);fresh(motor);fresh(music);fresh(fe);fresh(overlay);fresh(speech);fresh(clicks);
  rules=std::move(campaign.catalog);
  fresh(engine);fresh(campaign);fresh(geometry);fresh(scene);fresh(guide);fresh(routeView);
  fresh(audience);fresh(movers);fresh(tunnel);fresh(atlas);fresh(hudData);fresh(mini);
  gridStream.leave();irKeys.reset();raceKeys.reset();cost.resetWindow();EventCard::resident=nullptr;
  playerName="INTEGRA";roadKey=1;worldKey=99;raceNumber=roundNumber=shiftLatch=0;
  gridCars=10;firstTraffic=4;showcase=customWorld=paused=resourceChanged=false;
  activeGrid=roadDir=visualDir=audioDir="romfs:/";automatic=true;
 }
 return result;
}
