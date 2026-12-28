struct MeshCar:marks46::Capacity {
 bool m3=false;
 // Traffic LOD follows the actor, even when two actors share a mesh.
 signed char trafficLod=-1;
 float trafficWidth=2.52f,trafficLength=5.25f;
 void measureTraffic(){
  int loX=32767,hiX=-32768,loY=32767,hiY=-32768;
  for(unsigned i=0;i<vertexCount;++i){
   s16 v[2];memcpy(v,vertices+20*i,sizeof v);
   loX=min(loX,int(v[0]));hiX=max(hiX,int(v[0]));
   loY=min(loY,int(v[1]));hiY=max(hiY,int(v[1]));
  }
  // Wheel vertices may be pivot-relative. Keep the authored body extents.
  if(hiX>loX&&hiY>loY){
   trafficWidth=max(1.5f,(hiX-loX)/2048.f);
   trafficLength=max(2.5f,(hiY-loY)/2048.f);
  }
  trafficLod=-1;
 }
 u32 storage=0,vertexCount=0;bool vram=false;
 u8* vertices=nullptr;u16* indices=nullptr;
 vector<Batch> draws;
 struct Variant{u32 slot,key;};
 vector<Variant> options;
 array<u32,5> finishes{};
 vector<Batch> all;
 vector<Span> rear;
 vector<u16> rearData;
 vector<u32> rearMap;
 vector<u16> original;
 vector<u8> weights;
 unsigned skin=0,prior=0,revision=~0u;
 films33::Keys applied{};
 unsigned indexCount=0,rimOffset=0,rimKey=0,vinylKey=0,lightKey=0;
 vector<Batch> wheels,logos,brakes;
 unsigned brakeStage=0;
 array<u32,120> signs{};
 array<u32,logoN> logoImages{};
 float pivots[4][3]{};
};
static MeshCar models[4+nfsu::kRaceTrafficCapacity];
static void resetTrafficLod(){for(auto& car:models)car.trafficLod=-1;}
static vector<C3D_Tex> paint;
struct LodCar{
 u32 storage=0,vertexCount=0;bool vram=false;
 u8* vertices=nullptr;
 u16* indices=nullptr;
 vector<Batch> levels[2];
};
static LodCar reduced[4+nfsu::kRaceTrafficCapacity];
static vector<Span> shell[10];
static vector<u16> shellData;
// Six adjacent triangles share one conservative clip test. Only rigid
// rival parts use these bounds. Wheels use separate suspension matrices.
struct BodyBlock {
 s16 lo[3],hi[3];
};
static constexpr unsigned bodyStep=18;
static vector<BodyBlock> bodyBounds;
static vector<u32> blockStart[10];
static bool makeBounds(){
 bodyBounds.reserve(shellData.size()/bodyStep+1024);
 for(unsigned key=1;key<10;++key){
  unsigned id=key<4?key:1+(key-4)/2;
  auto& draws=key<4?models[id].draws:reduced[id].levels[key%2];
  auto vertices=key<4?models[id].vertices:reduced[id].vertices;
  auto vertexCount=key<4?models[id].vertexCount:reduced[id].vertexCount;
  auto& starts=blockStart[key];
  starts.resize(shell[key].size(),~0u);
  for(unsigned j=0;j<starts.size();++j){
   auto span=shell[key][j];
   if(span.first==~0u||!span.n)continue;
   if(draws[j%draws.size()].bank%16)return false;
   starts[j]=bodyBounds.size();
   auto src=shellData.data()+span.first;
   for(unsigned k=0;k<span.n;k+=bodyStep){
    BodyBlock box={{32767,32767,32767},{-32768,-32768,-32768}};
    for(unsigned t=k;t<min<unsigned>(k+bodyStep,span.n);++t){
     if(src[t]>=vertexCount)return false;
     s16 p[4];memcpy(p,vertices+20*src[t],8);
     if(p[3]!=1)return false;
     for(int l=0;l<3;++l){
      box.lo[l]=min(box.lo[l],p[l]);box.hi[l]=max(box.hi[l],p[l]);
     }
    }
    bodyBounds.push_back(box);
   }
  }
 }
 return true;
}
struct BodyEdge {
 float x,y,z,w;
 bool near(const C3D_Mtx& m){
  // PerspTilt maps screen X to clip Y. The more restrictive side plane
  // is sufficient. Ignoring the other planes can only retain extra faces.
  const auto& h=m.r[1];const auto& v=m.r[3];
  float sign=h.w<0?-1.f:1.f;
  x=v.x-sign*h.x;y=v.y-sign*h.y;z=v.z-sign*h.z;
  w=(v.w-sign*h.w+.055f)*2048.f;
  return w<4.f*2048;
 }
 unsigned compact(u16* dst,const u16* src,unsigned n,u32 first) const{
  const auto* box=bodyBounds.data()+first;
  unsigned run=0,out=0;
  for(unsigned i=0;i<n;i+=bodyStep,++box){
   float side=w+x*(x<0?box->lo[0]:box->hi[0])
               +y*(y<0?box->lo[1]:box->hi[1])
               +z*(z<0?box->lo[2]:box->hi[2]);
   if(side>=0)continue;
   if(i>run){memcpy(dst+out,src+run,2*(i-run));out+=i-run;}
   run=i+bodyStep;
  }
  if(n>run){memcpy(dst+out,src+run,2*(n-run));out+=n-run;}
  return out;
 }
};
static bool readShell(){
 ifstream f(visualDir+"shell.bin",ios::binary);
 auto take=[&](void* p,size_t n){return p&&bool(f.read((char*)p,n));};
 u32 h[4];
 if(!take(h,16)||h[0]!=0x33564853||h[1]!=19||!h[3]||h[3]>900000)return false;
 unsigned n=0;
 for(int i=0;i<10;i++){
  if((i<4?unsigned(i):1u+(i-4)/2)>=firstTraffic)continue;
  const auto& groups=i<4?models[i].draws:reduced[1+(i-4)/2].levels[i%2];
  if(groups.empty())return false;
  auto& a=shell[i];a.resize(groups.size()*19);
  if(!take(a.data(),a.size()*sizeof(Span)))return false;
  for(unsigned j=0;j<a.size();j++){
   auto s=a[j];
   if(s.n%3||s.n>groups[j%groups.size()].n||
      (s.first!=~0u&&(s.first>h[3]||s.n>h[3]-s.first)))return false;
  }
  n+=a.size();
 }
 shellData.resize(h[3]);
 return n==h[2]&&take(shellData.data(),2*shellData.size())&&makeBounds();
}
static bool readLevels(){
 ifstream f(visualDir+"reduced.bin",ios::binary);
 auto take=[&](void* p,size_t n){return p&&bool(f.read((char*)p,n));};
 u32 h[2];
 if(!take(h,8)||h[0]!=0x33444f4c||h[1]!=gridCars-1)return false;
 for(unsigned id=1;id<gridCars;id++){
  auto& out=reduced[id];
  if(!take(h,8)||!h[0]||h[0]>=65536||!h[1]||h[1]>100000)return false;
  unsigned nv=h[0],ni=h[1];
  out.vertexCount=nv;out.storage=(nv*20+127)&~127u;
  out.vertices=(u8*)linearAlloc(out.storage);out.indices=(u16*)linearAlloc(ni*2);
  if(!take(out.vertices,nv*20)||!take(out.indices,ni*2))return false;
  memset(out.vertices+nv*20,0,out.storage-nv*20);
  for(unsigned j=0;j<ni;j++)if(out.indices[j]>=nv)return false;
  unsigned at=0;
  for(int i=0;i<2;i++){
   if(!take(h,8)||!h[1]||h[1]>128||h[0]>ni-at)return false;
   out.levels[i].resize(h[1]);
   unsigned first=0;
   for(auto& b:out.levels[i]){
    if(!take(&b,16)||b.first!=first||!b.n||b.n%3||b.n>h[0]-first||b.tex>=4096||
       b.tex%1024>=paint.size()||b.bank%16>4)return false;
    b.first+=at;first+=b.n;
   }
   if(first!=h[0])return false;
   at+=first;
  }
  if(at!=ni)return false;
  note("level loaded",id);
 }
 return true;
}

struct RoadLamp {float x,y,z,r,g,b;};
static RoadLamp roadLamps[1024];
static unsigned lampCount=0;
// The tint has a hard 24 m radius. Preserve source order and include
// a 16 m movement allowance plus slack for float rounding. Rebuild after
// teleports and on grid changes. No pointer into a live simulation.
struct LampSet{
 float x=0,y=0;unsigned n=0;bool valid=false;
 u16 ids[size(roadLamps)];
 void update(float px,float py){
  if(valid&&fabsf(x-px)<=16&&fabsf(y-py)<=16)return;
  n=0;x=px;y=py;valid=true;
  for(unsigned i=0;i<lampCount;++i){
   auto& l=roadLamps[i];
   if(fabsf(l.x-x)<=41&&fabsf(l.y-y)<=41)ids[n++]=i;
  }
 }
};
static LampSet lampSets[4+nfsu::kRaceTrafficCapacity];
static u32 paintTint(unsigned id,const VehicleImage& s){
 float bright[3]={222,228,244};
 float x=float(s.position.x),y=float(s.position.y),z=float(s.position.z);
 auto& set=lampSets[id];set.update(x,y);
#ifdef WORK_CHECK
 for(unsigned i=0;i<lampCount;++i){
  auto& l=roadLamps[i];
  if(fabsf(x-l.x)<24&&fabsf(y-l.y)<24&&!binary_search(set.ids,set.ids+set.n,i))
   throw runtime_error("lamp omitted");
 }
#endif
 for(unsigned i=0;i<set.n;++i){
  const auto& l=roadLamps[set.ids[i]];
  float dx=l.x-x,dy=l.y-y,dz=l.z-z;
  float a=1-(dx*dx+dy*dy+dz*dz)*(1.f/576);
  if(a<=0)continue;
  float power=.28f*a*a;
  bright[0]+=l.r*power;bright[1]+=l.g*power;bright[2]+=l.b*power;
 }
 return rgb(min(255.f,bright[0]),min(255.f,bright[1]),min(255.f,bright[2]));
}
// The optional chase cache belongs to the body mesh, never to the grid.
static bool readRear(MeshCar& m){
 ifstream f("romfs:/shop/"+playerName+"/rear.bin",ios::binary);
 auto take=[&](void* p,size_t n){return p&&bool(f.read((char*)p,n));};
 u32 h[4];
 if(!take(h,16)||h[0]!=0x31524b53||h[1]!=7||h[2]!=7*m.all.size()||!h[3]||h[3]>7*m.indexCount)return false;
 vector<Span> spans(h[2]);vector<u16> ids(h[3]);
 if(!take(spans.data(),spans.size()*8)||!take(ids.data(),ids.size()*2))return false;
 for(unsigned j=0;j<spans.size();++j){
  auto& b=m.all[j%m.all.size()];auto s=spans[j];
  if(s.first==~0u)continue;
  if(b.bank%16||b.tex>=1024||s.n%3||s.n>b.n||s.first>h[3]||s.n>h[3]-s.first)return false;
 }
 for(auto v:ids)if(v>=m.vertexCount)return false;
 m.rear.swap(spans);m.rearData.swap(ids);return true;
}
static bool readCar(bool parts=false,bool replacePlayer=false){
 if(!parts){
 ifstream lights(customWorld?roadDir+"lights.bin":"romfs:/lights.bin",ios::binary);
 lights.seekg(0,ios::end);auto bytes=lights.tellg();lights.seekg(0);
 if(bytes<=0||bytes>streamoff(sizeof roadLamps)||bytes%sizeof(RoadLamp)!=0||
    !lights.read((char*)roadLamps,bytes))return false;
 lampCount=unsigned(bytes)/sizeof(RoadLamp);
 for(auto& set:lampSets)set.valid=false;
 }
 vector<char> buffer(128*1024);
 ifstream f;f.rdbuf()->pubsetbuf(buffer.data(),buffer.size());
 const bool m3=parts&&(showcase?playerName=="M3GTR":engine.m3);
 f.open((m3?"romfs:/shop/M3GTR/":parts?"romfs:/shop/"+playerName+"/":visualDir)+"cars.bin",ios::binary);
 auto read=[&](void* p,size_t n){return p&&bool(f.read((char*)p,n));};
 u32 h[3];
 if(!read(h,8)||h[0]!=0x3144464e||!h[1]||h[1]>512)return false;
 unsigned offset=paint.size();
 if(offset+h[1]>1024)return false;
 paint.resize(offset+h[1]);
 for(unsigned index=offset;index<paint.size();++index){
  auto& t=paint[index];
  if(!read(h,12)||h[2]>1)return false;
  for(int j=0;j<2;j++)if(h[j]<8||h[j]>512||(h[j]&(h[j]-1)))return false;
  if(!C3D_TexInit(&t,h[0],h[1],h[2]?GPU_RGBA4:GPU_RGBA5551)||!read(t.data,h[0]*h[1]*2))return false;
  C3D_TexSetFilter(&t,GPU_LINEAR,GPU_LINEAR);
  C3D_TexSetWrap(&t,GPU_REPEAT,GPU_REPEAT);C3D_TexFlush(&t);
 }
 for(unsigned id=0;id<(parts?1:gridCars);++id){
  auto& m=models[id];
  if(!read(h,12)||!h[0]||h[0]>65535||!h[1]||h[1]>(parts?350000u:100000u)||!h[2]||h[2]>(parts?1024u:128u)||!read(m.pivots,48))return false;
  m.draws.resize(h[2]);unsigned cursor=0;
  for(auto& b:m.draws){
   if(!read(&b,16)||b.first!=cursor||!b.n||b.n%3||b.n>h[1]-cursor||b.tex>=4096||
       b.tex%1024+offset>=paint.size()||b.bank%16>8)return false;
   if(parts&&((b.bank>>4)&15)==6){
    if(b.tex%1024+offset+1>=paint.size())return false;
    auto& a=paint[b.tex%1024+offset];auto& z=paint[b.tex%1024+offset+1];
    if(a.width!=z.width||a.height!=z.height||a.fmt!=z.fmt)return false;
   }
   b.tex+=offset;cursor+=b.n;
  }
  // Keep the stock draw descriptors for readShell. The customized driver
  // uses a separate mesh and never reads stock vertices or sector indices.
  if(replacePlayer&&!parts&&!id){
   if(cursor!=h[1]||!f.seekg(h[0]*20+h[1]*2,ios::cur))return false;
   continue;
  }
  m.vertexCount=h[0];m.storage=(h[0]*20+127)&~127u;
  m.indexCount=h[1];
  if(parts&&!m3)m.storage+=((MeshCar::addV+MeshCar::logoV)*20+127)&~127u;
  m.vertices=(u8*)linearAlloc(m.storage);m.indices=(u16*)linearAlloc((h[1]+(parts&&!m3?MeshCar::addI+MeshCar::logoI:0))*2);
  if(cursor!=h[1]||!read(m.vertices,h[0]*20)||!read(m.indices,h[1]*2))return false;
  if(!parts&&id>=firstTraffic)m.measureTraffic();
  memset(m.vertices+h[0]*20,0,m.storage-h[0]*20);
  if(showcase&&(R_FAILED(GSPGPU_FlushDataCache(m.vertices,m.storage))||
               R_FAILED(GSPGPU_FlushDataCache(m.indices,h[1]*2))))return false;
  for(unsigned i=0;i<h[1];++i)if(m.indices[i]>=h[0])return false;
 }
 if(parts){
  auto& m=models[0];
  if(m3){
   m.m3=true;m.all.swap(m.draws);m.draws.reserve(m.all.size());
   return f.peek()==EOF;
  }
  if(!read(h,12)||h[0]!=0x33425244||!h[1]||h[1]>255||h[2]>=paint.size()-offset)return false;
  m.skin=h[2]+offset;m.options.resize(h[1]);
  if(!read(m.options.data(),m.options.size()*8))return false;
  for(auto& p:m.options)if(p.slot>=fe.dress.size())return false;
  for(auto& b:m.draws)if(((b.bank>>8)&255)>=m.options.size()||((b.bank>>16)&&((b.bank>>16)<37||(b.bank>>16)>40)))return false;
  auto& t=paint[m.skin];
  if(t.width!=512||t.height!=512||t.fmt!=GPU_RGBA5551)return false;
  m.weights.resize(512*512);
  if(!read(m.weights.data(),m.weights.size()))return false;
  auto* p=static_cast<u16*>(t.data);m.original.assign(p,p+m.weights.size());
  m.all.swap(m.draws);m.draws.reserve(m.all.size()+12);
  if(!showcase&&!readRear(m))careerTrace("No optional chase cache");
  m.rimOffset=paint.size();
  if(m.rimOffset+4+MeshCar::logoN>1024||m.vertexCount+MeshCar::addV+MeshCar::logoV>65535)return false;
  paint.resize(m.rimOffset+4+MeshCar::logoN);
 }
 note("cars",linearSpaceFree());return true;
}
// The physics worker and PICA otherwise compete for main memory precisely
// when all four bodies are in view. Keep only immutable mesh vertices in
// VRAM. CPU-readable index sets stay in linear memory for sector clipping.
static void warmMeshes(){
 unsigned bytes=0;
 auto promote=[&](auto& m){
  if(!m.vertices||m.storage+768*1024>vramSpaceFree())return;
  u8* fast=static_cast<u8*>(vramAlloc(m.storage));
  if(!fast)return;
  if(R_FAILED(GSPGPU_FlushDataCache(m.vertices,m.storage))){vramFree(fast);return;}
  C3D_SyncTextureCopy((u32*)m.vertices,0,(u32*)fast,0,m.storage,8);
  linearFree(m.vertices);m.vertices=fast;m.vram=true;bytes+=m.storage;
 };
 for(unsigned i=0;i<4;++i)promote(models[i]);
 for(unsigned i=1;i<4;++i)promote(reduced[i]);
 note("mesh VRAM",bytes);
}
static void freeCars(){
 for(auto& t:paint)if(t.data)C3D_TexDelete(&t);
 for(auto& m:reduced){if(m.vertices){if(m.vram)vramFree(m.vertices);else linearFree(m.vertices);}if(m.indices)linearFree(m.indices);}
 for(auto& m:models){if(m.vertices){if(m.vram)vramFree(m.vertices);else linearFree(m.vertices);}if(m.indices)linearFree(m.indices);}
 for(auto& m:models)m={};
 for(auto& m:reduced)m={};
 for(auto& v:shell)v.clear();
 for(auto& v:blockStart)v.clear();
 paint.clear();decltype(shellData)().swap(shellData);bodyBounds.clear();
}
static void transform(const C3D_Mtx& x){
 C3D_Mtx out=x;
 for(auto& row:out.r){row.x/=2048;row.y/=2048;row.z/=2048;}
 C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER,mvp,&out);
}
static void vehicle(unsigned id,const VehicleImage& s,const ModelImage& spec,
                    const nfsu::CarAnimationState& animation,const C3D_Mtx& world,float focal,unsigned flame,float cx,float cy,float cz){
#ifdef CAR_CHECK
 unsigned before=cost.tris;
#endif
 if(id>=std::size(models)||gridCars>std::size(models)||firstTraffic<1||firstTraffic>4||
    (id>=firstTraffic&&(id-firstTraffic>=engine.trafficMesh.size()||id-firstTraffic>=engine.grid.traffic.size())))return;
 const unsigned model=id>=firstTraffic?firstTraffic+engine.trafficMesh[id-firstTraffic]:id;
 if(model>=gridCars)return;
 auto& mesh=models[model];auto& q=s.orientation;
 float x=q.x,y=q.y,z=q.z,w=q.w;
 // The packed model axes are right, forward, up.
 C3D_Mtx pose,car;
 Mtx_Identity(&pose);
 pose.r[0]=FVec4_New(-2*(x*y-z*w),1-2*(y*y+z*z),2*(x*z+y*w),s.position.x-square::ox);
 pose.r[1]=FVec4_New(-(1-2*(x*x+z*z)),2*(x*y+z*w),2*(y*z-x*w),s.position.y-square::oy);
 pose.r[2]=FVec4_New(-2*(y*z+x*w),2*(x*z-y*w),1-2*(x*x+y*y),s.position.z);
 auto& com=spec.handling.centre_of_mass;
 Mtx_Translate(&pose,com[1],-com[0],-com[2],true);
 Mtx_Multiply(&car,&world,&pose);
 const float depth=car.r[3].w;
 // Camera-space size only affects the render mesh. Keep the player untouched.
 int level=!id?-1:depth>30?1:depth>9.5f?0:-1;
 if(id>=firstTraffic){
  // PICA's tilted projection puts horizontal clip coordinates in row 1.
  // Include the broadside length and a small hysteresis band for passing.
  const float w=mesh.trafficWidth,l=mesh.trafficLength;
  float pixels=(fabsf(car.r[1].x)*200*w+fabsf(car.r[1].y)*200*l)/max(depth,1.f);
  pixels=max(pixels,focal*w/max(depth,1.f));
  level=pixels>(models[id].trafficLod<0?23:25)?-1:pixels<(models[id].trafficLod==1?10.75f:9.25f)?1:0;
  models[id].trafficLod=level;
 }
 auto& lod=reduced[model];
 auto* vertices=level<0?mesh.vertices:lod.vertices;
 auto* indices=level<0?mesh.indices:lod.indices;
 auto& draws=level<0?mesh.draws:lod.levels[level];
 auto buf=C3D_GetBufInfo();BufInfo_Init(buf);BufInfo_Add(buf,vertices,20,3,0x210);

 float lit=showcase?tunnel.illumination():0.f;
 u32 tint=showcase?rgb(219+36*lit,226+28*lit,244+11*lit):(id>=firstTraffic&&level>=0)?0:paintTint(id,s);
 float dx=cx-pose.r[0].w,dy=cy-pose.r[1].w,dz=cz-pose.r[2].w;
 float right=dx*pose.r[0].x+dy*pose.r[1].x+dz*pose.r[2].x;
 float along=dx*pose.r[0].y+dy*pose.r[1].y+dz*pose.r[2].y;
 float up=dx*pose.r[0].z+dy*pose.r[1].z+dz*pose.r[2].z-.53f;
 float radial=right*right+along*along;
 if(id<firstTraffic||level<0){
 float shift=.006f*pose.r[0].w+.009f*pose.r[1].w+
    (atan2f(pose.r[1].y,pose.r[0].y)-atan2f(right,-along))*(.5f/3.14159265f);
 if(showcase)shift+=tunnel.road.offset*.01f;
 float roll=clamp(up/sqrtf(radial+.0001f)*.18f,-.065f,.069f);
 C3D_FVUnifSet(GPU_VERTEX_SHADER,lightScroll,shift-floorf(shift),-roll,0,0);
 }
 bool inRace=fe.screen!=Garage::ready;
 bool remote=id>0&&id<firstTraffic&&radial>30.25f;
 const Span* subset=nullptr;
 const Span* trim=nullptr;
 if(!id&&!mesh.rearMap.empty()&&inRace&&!unfiltered&&streamed&&radial>17&&radial<225&&up>0&&up*up<.121f*radial){
  int sector=int(roundf(atan2f(right,-along)/.13962634f));
  if(abs(sector)<=3)trim=mesh.rear.data()+(sector+3)*mesh.all.size();
 }
 const u32* starts=nullptr;
 BodyEdge side{};
 if(!mesh.m3&&mesh.options.empty()&&inRace&&(level<0||!unfiltered)&&id<firstTraffic&&streamed&&radial>16&&up>=0&&up*up<.126f*radial){
  const float yaw=atan2f(right,-along);
  int rear=int(roundf(yaw/.13962634f));
  int slice=abs(rear)<=3?15+rear:(int(roundf(yaw*(6.f/3.14159265f)))+12)%12;
  unsigned key=level<0?id:4+2*(id-1)+level;
  // The far list may end with a lens missing from the original cache.
  size_t stride=shell[key].size()/19;
  size_t offset=size_t(slice)*stride;
  if(stride&&stride<=draws.size()&&offset+stride<=shell[key].size()){
   subset=&shell[key][offset];
   if(id&&side.near(car)&&offset+draws.size()<=blockStart[key].size())starts=&blockStart[key][offset];
  }
 }
 // Rear chase normally sees the tire tread. Skip only back-facing
 // spokes and backing plates. Account for the front wheel's steering.
 bool inward[4]{};
 if(inRace&&!remote&&id<firstTraffic&&along<-3.5f&&up>=0){
  float sn=sinf(s.steer_angle),cs=cosf(s.steer_angle);
  for(int k=0;k<4;k++){
   const float* p=mesh.pivots[k];
   const float x=right-p[0],y=along-p[1];
   const float face=k<2?x*cs+y*sn:x;
   inward[k]=(p[0]<0?-face:face)<-.34f;
  }
 }
 unsigned pass=99,material=99,prev=99,lastTexture=~0u;
 // Defer opaque-exported clear shells to the end. Their draw indices
 // must remain in the original order for the per-sector visibility lists.
 const unsigned baseCount=draws.size();
 unsigned glass=baseCount;
 for(unsigned i=0;i<baseCount||glass<baseCount;++i){
  bool coverPass=i>=baseCount;
  auto& b=draws[coverPass?glass++:i];
  unsigned wheel=b.bank%16,coat=(b.bank>>4)&15;
  if(coat==2&&!coverPass){glass=min(glass,i);continue;}
  if(coverPass&&coat!=2)continue;
  if(wheel&&((coat==8)!=remote))continue;
  if((coat==5||wheel>4)&&wheel&&inward[(wheel-1)%4])continue;
  if(coat==9&&inRace&&streamed&&id<firstTraffic&&dx*dx+dy*dy<=60*60)continue;
  if((coat==3&&along>0)||(coat==4&&along<0))continue;
  if(coat>=10&&coat!=flame)continue;
  unsigned count=b.n;
  const u16* data=indices+b.first;
  if(trim&&coat!=2&&coat!=6){
   unsigned k=mesh.rearMap[&b-draws.data()];
   if(k!=~0u&&trim[k].first!=~0u&&trim[k].n<=capacity-streamCount){
    count=trim[k].n;if(!count)continue;
    memcpy(streamed+streamCount,mesh.rearData.data()+trim[k].first,count*2);
    data=streamed+streamCount;streamCount+=count;
   }
  }
  if(subset&&coat!=2&&coat!=6){
   const Span& span=subset[&b-draws.data()];
   if(span.first!=~0u&&span.n<=capacity-streamCount){
    if(!span.n)continue;
    count=span.n;
    const auto* source=shellData.data()+span.first;
    if(starts){
     count=side.compact(streamed+streamCount,source,count,starts[&b-draws.data()]);
     if(!count)continue;
    }else memcpy(streamed+streamCount,source,count*2);
    data=streamed+streamCount;streamCount+=count;
   }
  }
  if(wheel!=prev){
   if(!wheel)transform(car);
   else{
    unsigned i=(wheel-1)%4;
    auto p=mesh.pivots[i];C3D_Mtx local=car;
    float travel=!inRace?tunnel.rise:nfsu::vehicle_visual_strut_compression(spec.handling.struts[i/2],s.wheels[i].compression);
    Mtx_Translate(&local,p[0],p[1],spec.handling.wheels[i].vertical+travel,true);
    if(i<2)Mtx_RotateZ(&local,s.steer_angle,true);
    if(wheel<=4)Mtx_RotateX(&local,-animation.wheel_phase[i],true);
    Mtx_Translate(&local,-p[0],-p[1],-p[2],true);
    transform(local);
   }
   prev=wheel;
  }
  unsigned channel=b.bank>>16;
  if(!id&&coat==5&&wheel&&wheel<=4&&mesh.rimKey)channel=41;
  u32 partColor=!id&&channel>=37&&channel<=41?mesh.finishes[channel-37]:0;
  unsigned shader=coat+(partColor?channel*16:0);
  if(material!=shader){
   auto e=C3D_GetTexEnv(1);C3D_TexEnvInit(e);
   if(coat==2){
    C3D_TexEnvSrc(e,C3D_Alpha,GPU_CONSTANT);
    C3D_TexEnvColor(e,rgb(255,255,255,22));
    C3D_TexEnvFunc(e,C3D_Alpha,GPU_REPLACE);
   }else if(partColor){
    // The wing and upgraded calipers use the body skin. Keep their
    // independent finishes separate from body paint and vinyls.
    auto src=channel==38||(channel==39&&mesh.brakeStage)?GPU_PRIMARY_COLOR:GPU_PREVIOUS;
    C3D_TexEnvSrc(e,C3D_RGB,src,GPU_CONSTANT);
    C3D_TexEnvColor(e,partColor);C3D_TexEnvFunc(e,C3D_RGB,GPU_MODULATE);
   }else if(coat==1){
    // Multiply the albedo by the local lamp tint, then add the clear coat.
    C3D_TexEnvSrc(e,C3D_RGB,GPU_PREVIOUS,GPU_CONSTANT);
    C3D_TexEnvColor(e,tint);C3D_TexEnvFunc(e,C3D_RGB,GPU_MODULATE);
   }else if(!id&&coat==7&&light33::lookup(115,fe.dress[115])){
    C3D_TexEnvSrc(e,C3D_Both,GPU_PREVIOUS,GPU_CONSTANT);
    C3D_TexEnvColor(e,light33::color(light33::lookup(115,fe.dress[115])));
    C3D_TexEnvFunc(e,C3D_RGB,GPU_MODULATE);
    C3D_TexEnvFunc(e,C3D_Alpha,GPU_MODULATE);
   }else if(id>=firstTraffic&&(coat==3||coat==4)){
    // Keep the direction cue at glancing angles and brighten only
    // the actual brake state carried by the simulation.
    float face=clamp(fabsf(along)/sqrtf(radial+.001f)*1.65f,.13f,1.f);
    int light=coat==4?239:animation.braking?255:179;
    C3D_TexEnvSrc(e,C3D_Both,GPU_PREVIOUS,GPU_CONSTANT,GPU_PRIMARY_COLOR);
    C3D_TexEnvColor(e,rgb(light,light,light,int(face*255)));
    C3D_TexEnvFunc(e,C3D_Both,GPU_MODULATE);
   }
   auto specular=C3D_GetTexEnv(2);C3D_TexEnvInit(specular);
   if(coat==1||coat==5||coat==7){
    C3D_TexEnvSrc(specular,C3D_RGB,GPU_TEXTURE1,coat==1?GPU_PRIMARY_COLOR:GPU_CONSTANT,GPU_PREVIOUS);
    C3D_TexEnvOpRgb(specular,GPU_TEVOP_RGB_SRC_COLOR,GPU_TEVOP_RGB_SRC_ALPHA,GPU_TEVOP_RGB_SRC_COLOR);
    C3D_TexEnvColor(specular,rgb(255,255,255,coat==5?56:id>=firstTraffic?40:84));
    C3D_TexEnvFunc(specular,C3D_RGB,GPU_MULTIPLY_ADD);
   }
   material=shader;
  }
  u32 mode=coat==2?2:b.tex/1024;
  if(pass!=mode||coat==9){
   C3D_AlphaTest(mode==1,GPU_GREATER,90);
   C3D_DepthTest(true,GPU_GEQUAL,mode<2?GPU_WRITE_ALL:GPU_WRITE_COLOR);
   C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,mode<2?GPU_ONE:GPU_SRC_ALPHA,
      mode<2?GPU_ZERO:(mode==3?GPU_ONE:GPU_ONE_MINUS_SRC_ALPHA),GPU_ONE,GPU_ZERO);
   pass=mode;
  }
  // Material 6 is a packed pair. Do not illuminate the unlit lens surround.
  unsigned texture=b.tex%1024;
  if(coat==6){
   if(animation.braking)++texture;
#ifdef FLEET_TEST35
   static int prevLamp=-1;
   if(!id&&int(animation.braking)!=prevLamp){
    prevLamp=animation.braking;careerTrace("lens35 brake=%d texture=%u",prevLamp,texture);
   }
#endif
  }
  if(lastTexture!=texture){lastTexture=texture;C3D_TexBind(0,&paint[lastTexture]);}
  ++cost.draws;cost.tris+=count/3;
  C3D_DrawElements(GPU_TRIANGLES,count,C3D_UNSIGNED_SHORT,data);
  if(!id&&coat==9&&mesh.lightKey&&!inRace){
   auto e=C3D_GetTexEnv(1);auto saved=*e;
   float clock=float(svcGetSystemTick()%(SYSCLOCK_ARM11*120ULL))/float(SYSCLOCK_ARM11);
   C3D_TexEnvSrc(e,C3D_RGB,GPU_PREVIOUS,GPU_CONSTANT);
   C3D_TexEnvColor(e,light33::color(light33::lookup(116,mesh.lightKey),clock));
   C3D_TexEnvFunc(e,C3D_RGB,GPU_MODULATE);
   C3D_TexBind(0,&paint[mesh.rimOffset+2]);
   C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_SRC_ALPHA,GPU_ONE,GPU_ONE,GPU_ZERO);
   C3D_DrawElements(GPU_TRIANGLES,count,C3D_UNSIGNED_SHORT,data);
   *C3D_GetTexEnv(1)=saved;
   ++cost.draws;cost.tris+=count/3;pass=~0u;lastTexture=~0u;
  }
 }
#ifdef CAR_CHECK
 static unsigned sample=0;
 if(!id)++sample;
 if(sample>=65&&sample%60==0&&sample<=840&&id<firstTraffic){
  auto f=fopen("sdmc:/ui-mix.log","a");
  if(f){
   fprintf(f,"car %u id%u depth %.2f radial %.2f right %.2f along %.2f up %.2f sector %d remote %d lod %d tris %u\n",sample,id,depth,sqrtf(radial),right,along,up,int(subset!=nullptr),int(remote),level,cost.tris-before);
   fclose(f);
  }
 }
#endif
}
