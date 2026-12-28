// Static retail road segment. Only the model matrix changes between copies.
// All allocations are owned by the showroom, never by the race renderer.
#include "nfsu/frontend_motion.h"
struct GarageRoom {
 struct Draw{
  u32 mode,index,start,count;
  float x,y,z,w,h,d;
  bool visible(const C3D_FVec (&planes)[4])const{
   for(const auto& p:planes){
    float m=x*p.x+y*p.y+z*p.z+p.w;
    if(m+w*fabsf(p.x)+h*fabsf(p.y)+d*fabsf(p.z)<-.1f)return false;
   }
   return true;
  }
 };
 vector<Draw> list;
 vector<C3D_Tex> images;
 u32 icons[128]{};
 u32 count=0;
 C3D_Tex atlas{},manufacturers{};
 u32 makes[16]{},numMakes=0;
 bool icon(u32 key,float x,float y,float w,u32 tint,bool brand=false){
  const auto* table=brand?makes:icons;
  const unsigned total=brand?numMakes:count,cols=brand?4u:8u;
  if(!key||!total)return false;
  u32 n=lower_bound(table,table+total,key)-table;
  if(n>=total||table[n]!=key)return false;
  for(int j:{0,1,2,0,2,3}){
   int a=j==1||j==2,b=j>=2;
   overlay.vertex(x+(a-.5f)*w,y+(b-.5f)*w*.5f,
    (n%cols*64+.5f+a*63)/(brand?256:512),(n/cols*32+.5f+b*31)/(brand?128:512),(const u8*)&tint);
  }
  return true;
 }
 void* points=nullptr;
 bool ready=false;
 nfsu::FrontendRoad road;
 uint16_t phase=0;
 float elapsed=0;
 float illumination()const{
  // Longitudinal locations of the four light markers in the repeated mesh.
  float best=20.f;
  for(float x:{41.3782f,16.8104f,-9.51995f,-35.6066f}){
   float delta=x-road.offset;delta-=100.f*roundf(delta*.01f);
   best=min(best,fabsf(delta));
  }
  return 1.f/(1.f+.052f*best*best);
 }
 float rise=0;
 float height()const{
  auto& w=engine.spec.handling.wheels[0];
  return w.radius-(w.vertical+rise)+.02f;
 }
 void advance(float dt,float speed){
  dt=clamp(dt,0.f,.1f);elapsed+=dt;
  road.target_kmh=speed;
  road.update(dt,u32(elapsed*4000));
  phase=nfsu::frontend_wheel_phase(phase,road.delta,max(.18f,engine.spec.handling.wheels[0].radius));
 }
 void release(){
  for(auto& t:images)if(t.data)C3D_TexDelete(&t);
  images.clear();list.clear();
  if(atlas.data){C3D_TexDelete(&atlas);atlas={};}
  if(manufacturers.data){C3D_TexDelete(&manufacturers);manufacturers={};}
  numMakes=count=0;
  if(points)linearFree(points);
  points=nullptr;ready=false;
 }
 bool read(FILE* f){
  u32 header[4];
  if(fread(header,16,1,f)!=1||header[0]!=0x37524d55||!header[1]||!header[2]||!header[3]||
     header[1]>128||header[2]>256||header[3]>65535)return false;
  images.reserve(header[1]);
  for(u32 j=0;j<header[1];++j){
   u32 a[3];
   if(fread(a,12,1,f)!=1)return false;
   auto dim=[](u32 n){return n>=8&&n<=256&&!(n&(n-1));};
   C3D_Tex tex{};
   if(!dim(a[0])||!dim(a[1])||a[2]>1||!C3D_TexInit(&tex,a[0],a[1],a[2]?GPU_RGBA4:GPU_RGBA5551))return false;
   images.push_back(tex);
   if(fread(tex.data,a[0]*a[1]*2,1,f)!=1)return false;
   C3D_TexSetFilter(&images.back(),GPU_LINEAR,GPU_LINEAR);
   C3D_TexSetWrap(&images.back(),GPU_REPEAT,GPU_REPEAT);
   C3D_TexFlush(&images.back());
  }
  list.resize(header[2]);
  if(fread(list.data(),sizeof(Draw),list.size(),f)!=list.size())return false;
  for(auto& b:list)if(b.mode>3||b.index>=images.size()||b.start>header[3]||b.count>header[3]-b.start||b.count%3)return false;
  auto size=header[3]*20;
  points=linearAlloc(size);
  return points&&fread(points,size,1,f)==1&&fgetc(f)==EOF&&R_SUCCEEDED(GSPGPU_FlushDataCache(points,size));
 }
 bool load(){
  FILE* f=fopen("romfs:/room.bin","rb");
  if(!f)return false;
  ready=read(f);fclose(f);
  if(ready){
   auto iconsFile=fopen("romfs:/icons.bin","rb");
   ready=iconsFile&&fread(&count,4,1,iconsFile)==1&&count&&count<=128&&
         fread(icons,4,count,iconsFile)==count&&is_sorted(icons,icons+count)&&
         overlay.texture(iconsFile,atlas,512,512);
   if(iconsFile)fclose(iconsFile);
   auto brands=fopen("romfs:/brands35.bin","rb");
   ready=ready&&brands&&fread(&numMakes,4,1,brands)==1&&numMakes&&numMakes<=16&&
       fread(makes,4,numMakes,brands)==numMakes&&is_sorted(makes,makes+numMakes)&&
       overlay.texture(brands,manufacturers,256,128);
   if(brands)fclose(brands);
  }
  if(!ready)release();
  careerTrace("showroom loaded=%u free=%u",unsigned(ready),linearSpaceFree());
  return ready;
 }
 void draw(const C3D_Mtx& world){
  if(!ready)return;
  auto buf=C3D_GetBufInfo();BufInfo_Init(buf);
  auto a=C3D_GetAttrInfo();AttrInfo_Init(a);
  AttrInfo_AddLoader(a,0,GPU_SHORT,4);AttrInfo_AddLoader(a,1,GPU_FLOAT,2);AttrInfo_AddLoader(a,2,GPU_UNSIGNED_BYTE,4);
  BufInfo_Add(buf,points,20,3,0x210);
  array<nfsu::FrontendRoadPlacement,5> where{};
  road.placements(1,where);
  for(int pass=0;pass<2;++pass){
   for(int order=0;order<5;++order){
    static constexpr int nearFirst[]={2,1,3,0,4};
    int k=nearFirst[pass?4-order:order];
    C3D_Mtx projection=world;
    Mtx_Translate(&projection,where[k].longitudinal,0,where[k].vertical,true);
    C3D_FVec planes[4];
    for(int axis=0;axis<2;axis++)for(int sign:{-1,1}){
     auto& w=projection.r[3];auto& v=projection.r[axis];
     planes[axis*2+(sign+1)/2]=FVec4_New(w.x+sign*v.x,w.y+sign*v.y,w.z+sign*v.z,w.w+sign*v.w);
    }
    for(auto& row:projection.r){row.x/=32;row.y/=32;row.z/=32;}
    bindStatic(projection);
    u32 previous=~0u;
    for(auto& b:list){
     if((b.mode>=2)!=bool(pass)||!b.visible(planes))continue;
     if(previous!=b.mode){
      C3D_AlphaTest(b.mode==1,GPU_GREATER,75);
      C3D_DepthTest(true,GPU_GEQUAL,pass?GPU_WRITE_COLOR:GPU_WRITE_ALL);
      C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,pass?GPU_SRC_ALPHA:GPU_ONE,
       pass?(b.mode==3?GPU_ONE:GPU_ONE_MINUS_SRC_ALPHA):GPU_ZERO,GPU_ONE,GPU_ZERO);
      previous=b.mode;
     }
     C3D_TexBind(0,&images[b.index]);
     C3D_DrawArrays(GPU_TRIANGLES,b.start,b.count);
    }
   }
  }
  C3D_DepthTest(true,GPU_GEQUAL,GPU_WRITE_ALL);
  C3D_AlphaTest(true,GPU_GREATER,76);
  C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_ONE,GPU_ZERO,GPU_ONE,GPU_ZERO);
 }
};
static GarageRoom tunnel;
