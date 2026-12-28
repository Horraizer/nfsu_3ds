// Visible road spans are already CPU-resident. Project onto this exact mesh,
// including crests and cross slopes, instead of rotating quads with the body.
struct Paving {
 struct V {s16 x,y,z,w,u,v;u32 rgba;};
 static_assert(sizeof(V)==16);
 static constexpr unsigned limit=4096;
 struct Patch {const Batch* b;};
 vector<u8> surface;
 vector<Patch> nearRoad;
 vector<Batch> tiles;
 vector<unsigned> nearby;
 vector<u32> offsets;
 vector<u16> floorIds;
 vector<unsigned> corridor;
 unsigned station=~0u;
 const vector<unsigned>& forwardSet(unsigned i){
  if(i==station)return corridor;
  station=i;corridor.clear();
  for(unsigned k=offsets[i];k<offsets[i+1];k++)corridor.push_back(floorIds[k]);
  return corridor;
 }
 bool loadCorridor(){
  ifstream f("romfs:/floors.bin",ios::binary);
  u32 h[4];
  if(!f.read((char*)h,sizeof h)||h[0]!=0x314f4c46||h[1]!=snaps.size()||
    h[2]!=tiles.size()||!h[3]||h[3]>h[1]*h[2])return false;
  offsets.resize(h[1]+1);floorIds.resize(h[3]);
  if(!f.read((char*)offsets.data(),4*offsets.size())||!f.read((char*)floorIds.data(),2*floorIds.size())||
     offsets[0]||offsets.back()!=h[3]||!is_sorted(offsets.begin(),offsets.end()))return false;
  for(unsigned i=0;i<h[1];++i){
   if(offsets[i]>=offsets[i+1])return false;
   for(unsigned j=offsets[i];j<offsets[i+1];++j)
    if(floorIds[j]>=h[2]||(j>offsets[i]&&floorIds[j-1]>=floorIds[j]))return false;
  }
  corridor.reserve(tiles.size());return true;
 }
 float lastX=-10000,lastY=-10000;
 const vector<unsigned>& visibleSet(float cx,float cy){
  float dx=cx-lastX,dy=cy-lastY;
  if(dx*dx+dy*dy>48*48){
   nearby.clear();lastX=cx;lastY=cy;
   // Expand by the full movement interval. No distance change at cell edges.
   for(auto& b:tiles){
    float x=b.x-cx,y=b.y-cy,r=48+468*1.75f+2*b.r;
    if(x*x+y*y<=r*r)nearby.push_back(unsigned(&b-tiles.data()));
   }
  }
  return nearby;
 }
 vector<u16> order;
 C3D_Tex stamp[2]{};
 V* out=nullptr;
 unsigned written=0;
 bool load(unsigned vertexCount){
  ifstream f(customWorld?roadDir+"paving.bin":"romfs:/paving.bin",ios::binary);
  auto read=[&](void* p,size_t size){return p&&bool(f.read((char*)p,size));};
  u32 h[4];
  if(!read(h,12)||h[0]!=0x31564150||h[1]>batches.size()||h[2]>tex.size())return false;
  unsigned count=h[1],images=h[2];surface.resize(batches.size());
  for(unsigned i=0;i<count;i++){
   u32 k;if(!read(&k,4)||k>=batches.size())return false;
   const auto& b=batches[k];
   if(b.tex>texMask)return false;
   surface[k]=1;
  }
  // Split draw groups use the original, disjoint index ranges.
  vector<unsigned> start;
  for(unsigned i=0;i<surface.size();i++)if(surface[i])start.push_back(i);
  sort(start.begin(),start.end(),[](unsigned a,unsigned b){return batches[a].first<batches[b].first;});
  for(unsigned i=0;i<surface.size();i++){
   auto& b=batches[i];
   auto t=upper_bound(start.begin(),start.end(),b.first,
      [](unsigned x,unsigned k){return x<batches[k].first;});
   if(t==start.begin())continue;
   const auto& parent=batches[t[-1]];
   if(b.first+b.n<=parent.first+parent.n&&b.bank==parent.bank&&b.tex==parent.tex)surface[i]=1;
  }
  for(unsigned i=0;i<images;i++){
   if(!read(h,16)||h[0]>=tex.size()||h[3]||h[1]<8||h[2]<8||h[1]>512||h[2]>512)return false;
   auto& t=tex[h[0]];
   C3D_Tex upgrade{};
   if(!C3D_TexInit(&upgrade,h[1],h[2],GPU_RGBA5551)){
    f.seekg(h[1]*h[2]*2,ios::cur);continue;
   }
   if(!read(upgrade.data,h[1]*h[2]*2)){C3D_TexDelete(&upgrade);return false;}
   C3D_TexSetFilter(&upgrade,GPU_LINEAR,GPU_LINEAR);
   C3D_TexSetWrap(&upgrade,GPU_REPEAT,GPU_REPEAT);
   C3D_TexDelete(&t);t=upgrade;
  }
  for(auto& t:stamp){
   if(!C3D_TexInit(&t,128,256,GPU_RGBA8)||!read(t.data,128*256*4))return false;
   C3D_TexSetFilter(&t,GPU_LINEAR,GPU_LINEAR);
   C3D_TexSetWrap(&t,GPU_CLAMP_TO_EDGE,GPU_CLAMP_TO_EDGE);
  }
  if(!read(h,8)||!h[0]||h[0]>8192||h[1]>baseCapacity)return false;
  tiles.resize(h[0]);order.resize(h[1]);
  if(!read(tiles.data(),sizeof(Batch)*tiles.size())||!read(order.data(),order.size()*2))return false;
  unsigned end=0;
  for(auto& t:tiles){
   if(t.first!=end||!t.n||t.n%3||t.n>order.size()-end||t.tex>=tex.size()||
       t.bank>=vertexCount||!(t.r>=0&&t.r<2000))return false;
   for(unsigned j=end;j<end+t.n;j++)if(order[j]>=vertexCount-t.bank)return false;
   end+=t.n;
  }
  if(end!=order.size()||(!customWorld&&!loadCorridor()))return false;
  nearby.reserve(tiles.size());nearRoad.reserve(192);
  out=(V*)linearAlloc(limit*sizeof(V));return out!=nullptr;
 }
 void begin(){nearRoad.clear();written=0;}
 void project(const VehicleImage& s,const ModelImage& spec,bool brake,C3D_Tex* neon,u32 glow){
  const auto& q=s.orientation;
  float fx=1.f-2*(q.y*q.y+q.z*q.z),fy=2*(q.x*q.y+q.w*q.z);
  float r=fx*fx+fy*fy;
  if(r<.64f)return;
  float inv=1.f/sqrtf(r);fx*=inv;fy*=inv;
  const auto& com=spec.handling.centre_of_mass;
  float cx=float(s.position.x-square::ox)-fx*com[0]+fy*com[1];
  float cy=float(s.position.y-square::oy)-fy*com[0]-fx*com[1];
  float road=s.position.z-.48f;
  float tilt=clamp(float(2*(q.x*q.z-q.w*q.y)),-.3f,.3f);
  unsigned first=written;
  for(auto span:nearRoad){
   const auto& b=*span.b;
   float dx=b.x-cx-4.9f*fx,dy=b.y-cy-4.9f*fy;
   if(dx*dx+dy*dy>(b.r+10)*(b.r+10))continue;
   const u8* base=verts+16*b.bank;
   for(unsigned j=b.first;j<b.first+b.n;j+=3){
    if(written+3>limit)break;
    unsigned clip=63;
    float ex[3],ey[3],ez[3],us[3],vs[3];
    for(unsigned k=0;k<3;k++){
     V& o=out[written+k];
     memcpy(&o,base+16*order[j+k],8);
     float x=o.x/square::unit-cx,y=o.y/square::unit-cy;
     ex[k]=x;ey[k]=y;ez[k]=o.z/square::unit;
     float u=x*fy-y*fx,v=x*fx+y*fy,h=ez[k]-road-tilt*v;
     float allowance=.88f+.19f*fabsf(v);
     clip&=(u< -3.75f)|((u>3.75f)<<1)|((v< -4)<<2)|((v>14)<<3)|
             ((h< -allowance)<<4)|((h>allowance)<<5);
     us[k]=u;vs[k]=v;
    }
    if(clip)continue;
    float ax=ex[1]-ex[0],ay=ey[1]-ey[0],az=ez[1]-ez[0];
    float bx=ex[2]-ex[0],by=ey[2]-ey[0],bz=ez[2]-ez[0];
    float nz=ax*by-bx*ay;
    if(nz<=0||fabsf(ay*bz-by*az)+fabsf(az*bx-bz*ax)>nz*.65f)continue;
    // Most nearby faces miss the projected light. Quantize only accepted UVs.
    for(unsigned k=0;k<3;k++){
     auto& o=out[written+k];float u=us[k],v=vs[k];
     o.u=(s16)clamp(512.f+u*(1024.f/7.5f),-32000.f,32000.f);
     o.v=(s16)clamp((v+4)*(1024.f/18),-32000.f,32000.f);
     o.rgba=0xffffffff;
    }
    written+=3;
   }
  }
  if(written==first)return;
  C3D_TexBind(0,&stamp[brake?1:0]);
  C3D_DrawArrays(GPU_TRIANGLES,first,written-first);
  cost.draws++;cost.tris+=(written-first)/3;
  if(neon){
   auto e=C3D_GetTexEnv(1);auto saved=*e;
   C3D_TexEnvSrc(e,C3D_RGB,GPU_PREVIOUS,GPU_CONSTANT);
   C3D_TexEnvColor(e,glow);C3D_TexEnvFunc(e,C3D_RGB,GPU_MODULATE);
   C3D_TexBind(0,neon);
   C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_SRC_ALPHA,GPU_ONE,GPU_ONE,GPU_ZERO);
   C3D_DrawArrays(GPU_TRIANGLES,first,written-first);
   *C3D_GetTexEnv(1)=saved;
   C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_SRC_ALPHA,GPU_ONE_MINUS_SRC_ALPHA,GPU_ONE,GPU_ZERO);
   cost.draws++;cost.tris+=(written-first)/3;
  }
 }
 bool publish(){return !written||R_SUCCEEDED(GSPGPU_FlushDataCache(out,written*sizeof(V)));}
 void release(){for(auto& t:stamp)C3D_TexDelete(&t);linearFree(out);}
};
static Paving paving;
