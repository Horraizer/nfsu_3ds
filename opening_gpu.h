// Every write and retirement occurs inside the FrameBegin fence.
struct OpeningGpu {
 vector<C3D_Tex> textures;
 opening::Vertex* vertices=nullptr;
 u16* indices=nullptr;
 const nfsu::StartCrowd* source=nullptr;
 void clear(){
  if(vertices)linearFree(vertices);
  if(indices)linearFree(indices);
  for(auto& t:textures)if(t.data)C3D_TexDelete(&t);
  textures.clear();ranges=true;vertices=nullptr;indices=nullptr;source=nullptr;
 }
 bool ranges=true;
#ifdef LOOP40
 int fault44=0;
#endif
 bool draw(opening::Starter& p,const C3D_Mtx& transform){
  if(!p.crowd||!p.crowd->visible()){clear();return true;}
  if(source!=p.crowd.get()||!p.paint.empty()){
   clear();
   // Publish only after all GPU allocations succeed.
   auto fail=[&](){clear();return false;};
   careerTrace("crowd v=%u i=%u linear=%u",unsigned(p.vertices.size()),unsigned(p.indices.size()),unsigned(linearSpaceFree()));
   textures.resize(p.paint.size());
   for(unsigned i=0;i<p.paint.size();++i){
    auto& img=p.paint[i];auto& t=textures[i];
    if(!C3D_TexInit(&t,img.w,img.h,GPU_RGBA5551))return fail();
    memcpy(t.data,img.pixels.data(),img.pixels.size()*2);
    C3D_TexSetFilter(&t,GPU_LINEAR,GPU_LINEAR);
    C3D_TexSetWrap(&t,GPU_REPEAT,GPU_REPEAT);C3D_TexFlush(&t);
   }
   vertices=(opening::Vertex*)linearAlloc(p.vertices.size()*sizeof(*vertices));
   indices=(u16*)linearAlloc(p.indices.size()*2);
#ifdef LOOP40
   if(fault44==1&&vertices){linearFree(vertices);vertices=nullptr;}
   if(fault44==2&&indices){linearFree(indices);indices=nullptr;}
#endif
   if(!vertices||!indices)return fail();
   memcpy(indices,p.indices.data(),p.indices.size()*2);
   if(R_FAILED(GSPGPU_FlushDataCache(indices,p.indices.size()*2)))ranges=false;
   source=p.crowd.get();p.paint.clear();
  }
  // Test the quantized pose of every actor against the current lens.
  // The start mesh uses 32 units per metre even on 16-unit city tracks.
  CityClip::Plane planes[4];
  for(unsigned i=0;i<4;i++){
   const auto& eye=transform.r[3];
   const auto& edge=transform.r[i/2];
   const float sign=i%2?1.f:-1.f;
   planes[i].set(eye,edge,sign);
   planes[i].w=(eye.w+sign*edge.w+1.5f)*32.f;
  }
  unsigned start=~0u,first=~0u,last=0;
  bool visible=false;
  for(auto& m:p.parts){
   if(m.start==start)continue;
   start=m.start;
   if(m.start==m.end){m.visible=visible=false;continue;}
   CityClip::Bounds box;
   memcpy(box.lo,m.lo,sizeof(m.lo));memcpy(box.hi,m.hi,sizeof(m.hi));
   visible=true;
   for(const auto& plane:planes)if(plane.outer(box)<0){visible=false;break;}
   m.visible=visible;
   if(!visible)continue;
   first=min(first,m.start);last=max(last,m.end);
   memcpy(vertices+m.start,p.vertices.data()+m.start,(m.end-m.start)*sizeof(*vertices));
  }
  if(first>=last)return true;
  if(R_FAILED(GSPGPU_FlushDataCache(vertices+first,(last-first)*sizeof(*vertices))))ranges=false;
  auto buf=C3D_GetBufInfo();BufInfo_Init(buf);
  BufInfo_Add(buf,vertices,sizeof(*vertices),3,0x210);
  C3D_Mtx w=transform;for(auto& r:w.r){r.x/=32;r.y/=32;r.z/=32;}
  bindStatic(w);
  C3D_AlphaTest(true,GPU_GREATER,90);
  C3D_DepthTest(true,GPU_GEQUAL,GPU_WRITE_ALL);
  C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_ONE,GPU_ZERO,GPU_ONE,GPU_ZERO);
  unsigned prev=~0u;start=~0u;
  for(auto& m:p.parts){
   if(m.start!=start){start=m.start;visible=m.visible;}
   if(!visible)continue;
   if(m.tex!=prev)C3D_TexBind(0,&textures[prev=m.tex]);
   ++cost.draws;cost.tris+=m.count/3;
   C3D_DrawElements(GPU_TRIANGLES,m.count,C3D_UNSIGNED_SHORT,indices+m.first);
  }
  return true;
 }
};
static OpeningGpu audience;
