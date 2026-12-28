#pragma once
#include "mode_hud.h"
#include "boost43.h"
// The shared front end and race HUD both submit ordered textured quads.
struct Overlay {
 struct V {float x,y,z,w,u,v;u8 c[4];};
 // Two 256-quad HUD passes plus 1024 quads for text and controls.
 static constexpr unsigned limit=1536*6;
 unsigned mapKey=99;
 V* vertices=nullptr;unsigned used=0;
 C3D_Tex gauge{},route{};
 nfsu::RaceHudFrame mapFrame;
 bool texture(FILE* f,C3D_Tex& t,unsigned w,unsigned h,bool repeat=false,bool drift=false){
  if((!t.data&&!C3D_TexInit(&t,w,h,GPU_RGBA4))||fread(t.data,2,w*h,f)!=w*h)return false;
  if(drift&&!atlas.boost_ready){
   FILE* src=fopen("romfs:/hud.dat","rb");
   if(!src)return false;
   atlas.boost_ready=handheld::driftBoost43(src,t.data,w,h);
   fclose(src);
   if(!atlas.boost_ready)return false;
  }
  C3D_TexSetFilter(&t,GPU_LINEAR,GPU_LINEAR);
  auto wrap=repeat?GPU_REPEAT:GPU_CLAMP_TO_EDGE;
  C3D_TexSetWrap(&t,wrap,wrap);C3D_TexFlush(&t);return true;
 }
 string priorCar;
 int rpm=0,gear=0;
 bool init(){
  unsigned key=roadKey;
  bool drag=key==4||key==92||key==11||(key>=1200&&key<1300),drift=key==3||key==13||key>=1300;
  string dial;
  if(drag){
   const string id=engine.m3?"M3GTR":playerName;
   static const char* const groups[][2]={
#include "dials41.inc"
   };
   for(auto& g:groups)if(id==g[0]){dial=g[1];break;}
   if(dial.empty())return false;
  }
  if(mapKey==key&&(!drag||priorCar==dial))return true;
  mapKey=99;
  atlas={};
  if(gauge.data){C3D_TexDelete(&gauge);gauge={};}
  if(!vertices)vertices=(V*)linearAlloc(sizeof(V)*limit);
  if(!vertices)return false;
  if(drag||drift){
   auto file=string("romfs:/hud-")+(drag?dial:key==13?"drift2":key>=1300?"drift"+to_string(key-1300):"drift")+".bin";
   FILE* f=fopen(file.c_str(),"rb");if(!f)return false;
   setvbuf(f,nullptr,_IOFBF,65536);
   bool ok=handheld::Stream<false>{f}.io(atlas,drag)&&texture(f,gauge,1024,atlas.height,false,drift)&&
      (drag||texture(f,route,256,256,true))&&fgetc(f)==EOF&&!ferror(f);
   fclose(f);
   if(ok){mapKey=key;priorCar=dial;}
   return ok;
  }
  FILE*f=fopen((customWorld?roadDir+"hud.dat":string("romfs:/hud.dat")).c_str(),"rb");
  if(!f||!vertices)return false;
  auto read=[&](auto& x){return fread(&x,sizeof x,1,f)==1;};
  setvbuf(f,nullptr,_IOFBF,65536);static_assert(sizeof atlas.map==72);
  bool ok=read(atlas.map)&&read(atlas.lap_fonts)&&read(atlas.lap_font_heights)&&
    read(atlas.finish_kerning)&&read(atlas.countdown.position)&&read(atlas.countdown.color)&&
    texture(f,gauge,1024,512)&&texture(f,route,256,256,true)&&atlas.map.valid;
  u32 marker=0;ok=ok&&read(marker)&&marker==0x424f4f53u;
  fclose(f);if(ok)mapKey=key;atlas.boost_ready=atlas.lap_ready=atlas.countdown_ready=ok;
  return ok;
 }
 void begin(bool lower){
  C3D_FrameDrawOn(lower?bot:top);
  C3D_BindProgram(&roadShader.program);
  auto a=C3D_GetAttrInfo();AttrInfo_Init(a);
  AttrInfo_AddLoader(a,0,GPU_FLOAT,4);AttrInfo_AddLoader(a,1,GPU_FLOAT,2);
  AttrInfo_AddLoader(a,2,GPU_UNSIGNED_BYTE,4);
  auto b=C3D_GetBufInfo();BufInfo_Init(b);BufInfo_Add(b,vertices,sizeof(V),3,0x210);
  for(int i=0;i<6;i++)C3D_TexEnvInit(C3D_GetTexEnv(i));
  C3D_CullFace(GPU_CULL_NONE);C3D_DepthTest(false,GPU_ALWAYS,GPU_WRITE_COLOR);
  C3D_AlphaTest(false,GPU_ALWAYS,0);
  C3D_Mtx ortho;Mtx_OrthoTilt(&ortho,0,lower?320:400,240,0,-1,1,true);
  for(int i=0;i<4;i++){ortho.r[i].z=ortho.r[i].w;ortho.r[i].w=0;}
  C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER,mvp,&ortho);
 }
 void batch(C3D_Tex& t,unsigned first,bool twice=false,bool add=false){
  if(first>=used)return;
  auto e=C3D_GetTexEnv(0);
  C3D_TexEnvSrc(e,C3D_Both,GPU_TEXTURE0,GPU_PRIMARY_COLOR,GPU_PRIMARY_COLOR);
  C3D_TexEnvFunc(e,C3D_Both,GPU_MODULATE);
  C3D_TexEnvScale(e,C3D_Both,twice?GPU_TEVSCALE_2:GPU_TEVSCALE_1);
  C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_SRC_ALPHA,add?GPU_ONE:GPU_ONE_MINUS_SRC_ALPHA,GPU_ONE,GPU_ZERO);
  C3D_TexBind(0,&t);C3D_DrawArrays(GPU_TRIANGLES,first,used-first);
 }
 void vertex(float x,float y,float u,float v,const u8* c,float w=1){
  if(used>=limit)return;
  V& p=vertices[used++];p={x*w,y*w,w,1,1024*u,1024*v,{}};
  memcpy(p.c,c,4);
 }
 // Use the same tracked dynamic buffer for solid and textured UI.
 // This keeps both screen command lists independent of private C2D buffers.
 void solid(float x,float y,u32 color){
  vertex(x,y,0,0,reinterpret_cast<const u8*>(&color));
 }
 void rect(float x,float y,float w,float h,u32 tl,u32 tr,u32 bl,u32 br){
  solid(x,y,tl);solid(x+w,y,tr);solid(x,y+h,bl);
  solid(x,y+h,bl);solid(x+w,y,tr);solid(x+w,y+h,br);
 }
 void colors(unsigned first){
  if(first>=used)return;
  auto e=C3D_GetTexEnv(0);C3D_TexEnvInit(e);
  C3D_TexEnvSrc(e,C3D_Both,GPU_PRIMARY_COLOR);
  C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_SRC_ALPHA,GPU_ONE_MINUS_SRC_ALPHA,GPU_ONE,GPU_ZERO);
  C3D_DrawArrays(GPU_TRIANGLES,first,used-first);
 }
 void hud(const nfsu::RaceHudFrame& data,bool lower){
  if(!data.quads)return;
  begin(lower);int mode=-1;unsigned first=used;
  auto flush=[&]{batch(mode==1?route:gauge,first,mode==2);first=used;};
  for(int i=0;i<data.quads;i++){
   auto q=data.vertices.data()+4*i;
   int draw=q->pz>0?1:q->pz==-2?2:0;
   if(draw!=mode){flush();mode=draw;}
   // Four transforms per quad. Keep both triangles in the original order,
   // including the winding. Do not read back from the GPU vertex buffer.
   if(limit-used<6)break;
   const bool enlarge=!lower&&!atlas.drift_ready&&atlas.drag_objects.empty();
   const bool dial=enlarge&&q->px>530&&q->py>220;
   const bool lap=enlarge&&q->px<260&&q->py<160;
   auto corner=[&](int j){
    const auto& p=q[j];float x=p.px*.5f,y=p.py*.5f,u=p.u,v=p.v,w=1;
    if(dial){x=396+(x-396)*1.20f;y=236+(y-236)*1.20f;}
    if(lap){x*=1.2f;y*=1.2f;}
    if(lower){x=(p.px-86*5.f/3)*.91f+160;y=(p.py-400)*.91f+105;}
    if(draw==1){w=1.f/max(.001f,p.pz);u=(u*1024-513)/256.f;v=(v*512-1)/256.f;}
    V out{x*w,y*w,w,1,1024*u,1024*v,{}};
    memcpy(out.c,p.color,4);return out;
   };
   const auto a=corner(0),c=corner(2);
   vertices[used++]=a;vertices[used++]=corner(1);vertices[used++]=c;
   vertices[used++]=a;vertices[used++]=c;vertices[used++]=corner(3);
  }
  flush();
 }
 bool countdown=false;
 void gather(bool metric,bool visible){
  rpm=int(engine.state().engine_rpm);gear=int(engine.state().gear);
  countdown=!visible&&nfsu::race_countdown_value(engine.session->timing_config(),engine.session->timing())!=0;
  mapFrame.quads=0;
  hudData.quads=0;hudData.shown_drift_notice=false;
  if(engine.session->start_cinematic())return;
  // Drag and drift retain clocks and notifications between frames. The
  // lower-screen map has its own heading filter even with the HUD off.
  if(visible||countdown||engine.drag()||engine.drift()){
   nfsu::build_race_hud_frame(*engine.session,atlas,800,480,hudData,metric);
   if(hudData.shown_drift_notice)engine.session->consume_drift_notice();
  }
  if(!engine.drag())nfsu::append_race_minimap(*engine.session,atlas,1280,720,mini,mapFrame);
 }
 void race(bool visible){
  if(visible||countdown)hud(hudData,false);
  hud(mapFrame,true);
 }
 void close(){if(vertices)linearFree(vertices);if(gauge.data)C3D_TexDelete(&gauge);if(route.data)C3D_TexDelete(&route);}
};
static Overlay overlay;
