// Staged with the same tick as cars. No render-thread reads of live bodies.
struct MovingSet {
 struct Item { u32 first,n,tex,hash,mode;float radius; };
 struct Placement { u32 hash; C3D_Mtx pose; };
 vector<Item> batches;
 vector<C3D_Tex> textures;
 Placement instances[nfsu::kRaceWorldObjectCapacity];
 u8* data=nullptr;
 unsigned count=0;
 bool logged=false;
 void release(){
  for(auto& t:textures)if(t.data)C3D_TexDelete(&t);
  textures.clear();batches.clear();count=0;logged=false;
  if(data)linearFree(data);
  data=nullptr;
 }
 bool load(unsigned key){
  release();
  ifstream f("romfs:/Motion/"+to_string(key)+".vtx",ios::binary);
  auto read=[&](void* p,size_t bytes){return bool(f.read((char*)p,bytes));};
  u32 nt,nb,nv;
  if(!read(&nt,4)||!read(&nb,4)||!read(&nv,4)||nt>48||nb>128||nv>65535)return false;
  if(!nt&&!nb&&!nv)return engine.session&&engine.session->course().world_objects.empty()&&f.peek()==EOF;
  if(!nt||!nb||!nv)return false;
  textures.resize(nt);
  for(auto& t:textures){
   u32 w,h,m;
   if(!read(&w,4)||!read(&h,4)||!read(&m,4)||w<8||h<8||w>128||h>128||m>1||
      !C3D_TexInit(&t,w,h,m?GPU_RGBA4:GPU_RGBA5551)||!read(t.data,w*h*2))return false;
   C3D_TexSetFilter(&t,GPU_LINEAR,GPU_LINEAR);
   C3D_TexSetWrap(&t,GPU_REPEAT,GPU_REPEAT);C3D_TexFlush(&t);
  }
  batches.resize(nb);
  static_assert(sizeof(Item)==24);
  if(!read(batches.data(),nb*sizeof(Item)))return false;
  for(auto& b:batches)if(b.tex>=nt||b.first>nv||b.n>nv-b.first||b.n%3||b.mode>3)return false;
  data=(u8*)linearAlloc(16*nv);
  if(!data||!read(data,16*nv))return false;
  GSPGPU_FlushDataCache(data,16*nv);
  return true;
 }
 void capture(const nfsu::RaceSession& session){
  count=0;
  auto& list=session.course().world_objects;
  for(unsigned i=0;i<list.size()&&count<nfsu::kRaceWorldObjectCapacity;i++){
   auto state=session.world_object_state(i);
   if(!state)continue;
   auto& p=instances[count++];p.hash=list[i].model;
   auto& body=state->rigid_body;
   Mtx_Identity(&p.pose);
   for(unsigned k=0;k<3;k++){
    auto& r=p.pose.r[k];r.x=body.axes[0][k]/64.f;r.y=body.axes[1][k]/64.f;r.z=body.axes[2][k]/64.f;
    r.w=body.position[k]-(k==0?square::ox:k==1?square::oy:0.f);
   }
  }
 }
 void draw(const C3D_Mtx& world,const C3D_Mtx& restore,float cx,float cy,float ax,float ay,float edge){
  if(!data||!count)return;
  bool active=false;
  for(unsigned i=0;i<count;i++){
   auto& p=instances[i];bool bound=false;
   float x=p.pose.r[0].w-cx,y=p.pose.r[1].w-cy,d=x*ax+y*ay;
   for(auto& b:batches){
    if(b.hash!=p.hash||d< -b.radius||d>428+b.radius||fabsf(x*ay-y*ax)>edge*max(0.f,d)+2*b.radius+2)continue;
    if(!active){
     auto buf=C3D_GetBufInfo();BufInfo_Init(buf);BufInfo_Add(buf,data,16,3,0x210);
     active=true;
    }
    if(!bound){
     C3D_Mtx combined;Mtx_Multiply(&combined,&world,&p.pose);bindStatic(combined);bound=true;
    }
    C3D_AlphaTest(b.mode==1,GPU_GREATER,90);
    C3D_DepthTest(true,GPU_GEQUAL,b.mode<2?GPU_WRITE_ALL:GPU_WRITE_COLOR);
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,b.mode<2?GPU_ONE:GPU_SRC_ALPHA,
      b.mode<2?GPU_ZERO:(b.mode==3?GPU_ONE:GPU_ONE_MINUS_SRC_ALPHA),GPU_ONE,GPU_ZERO);
    C3D_TexBind(0,&textures[b.tex]);C3D_DrawArrays(GPU_TRIANGLES,b.first,b.n);
    ++cost.draws;cost.tris+=b.n/3;
    if(!logged){careerTrace("motion submit id=%u n=%u",p.hash,b.n);logged=true;}
   }
  }
  if(active)bindStatic(restore);
 }
};
static MovingSet movers;
