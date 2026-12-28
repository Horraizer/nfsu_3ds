// Ordered shared frontend quads. Atlas shelves never cross a 1024-row page.
extern "C" const u32 static_shader[],static_shader_size;
struct HandheldUi {
 struct Vertex{float x,y,z,w,u,v;u8 color[4];};
 static constexpr unsigned side=1024;
 static constexpr unsigned capacity=kFrontendUiMaxQuads*6+6;
 C3D_RenderTarget* top=nullptr;
 static inline GpuProgram42 menuShader;
 int matrix=-1;
 bool initialized=false;
 Vertex* vertices=nullptr;
 C3D_Tex tex[4]{};
 unsigned count=0,height=0;
 static unsigned spread(unsigned i){return (i&1)|((i&2)<<1)|((i&4)<<2);}
 // The normal menu, profile chooser and welcome share a fixed camera.
 // Replay the shared renderer's moving tunnel, lamps, reflections and
 // car at 25 Hz. Keep user input and the menu animation at display rate.
 static constexpr unsigned nScene=183;
 C3D_Tex scene[nScene]{};
 unsigned ready=0;
#ifdef SCRIPT
 life46::CommandPeak usage46;
#endif
 u64 epoch=0;
 FILE* sceneFile=nullptr;
 void loadNext(){
  auto& t=scene[ready];
  require(C3D_TexInit(&t,512,256,GPU_ETC1),"menu frame allocation");
  ++ready;
  // Read a frame in one operation, then unpack the rows backwards in place.
  auto* buf=static_cast<u8*>(t.data);
  require(fread(buf,1,48000,sceneFile)==48000,"menu frame data");
  for(int row=29;row>=0;--row){
   auto* dst=buf+row*2048;
   memmove(dst,buf+row*1600,1600);
   memcpy(dst+1600,dst+1568,32);
   memset(dst+1632,0,416);
  }
  memset(buf+30*2048,0,4096);
  C3D_TexSetFilter(&t,GPU_LINEAR,GPU_LINEAR);
  C3D_TexSetWrap(&t,GPU_CLAMP_TO_EDGE,GPU_CLAMP_TO_EDGE);
  C3D_TexFlush(&t);
  if(ready==nScene){fclose(sceneFile);sceneFile=nullptr;}
 }
 void openScene(){
  sceneFile=std::fopen("romfs:/eddie.etc","rb");
  require(sceneFile!=nullptr,"menu Skyline data");
  setvbuf(sceneFile,nullptr,_IOFBF,65536);
  for(unsigned i=0;i<4;i++)loadNext();
  logline("menu Skyline ready=%u linear=%u",ready,unsigned(linearSpaceFree()));
 }
 void setup(const FrontendUiAtlas& atlas){
  height=atlas.height;
  logline("atlas width=%u height=%u",atlas.width,height);
  require(atlas.width==side&&height&&height<=4*side&&atlas.rgba.size()==size_t(height)*side*4,"atlas storage");
  initialized=C3D_Init(0x80000);require(initialized,"GPU begin");
  top=C2D_CreateScreenTarget(GFX_TOP,GFX_LEFT);
  require(top!=nullptr,"screen target");
  require(menuShader.load(static_shader,static_shader_size),"UI shader");
  matrix=shaderInstanceGetUniformLocation(menuShader.program.vertexShader,"transform");
  require(matrix>=0,"UI projection");
  vertices=static_cast<Vertex*>(linearAlloc(sizeof(Vertex)*capacity));
  require(vertices,"UI vertices");
  for(unsigned start=0;start<height;start+=side){
   unsigned h=8;
   while(h<side&&h<height-start)h*=2;
   auto& t=tex[count];
   require(C3D_TexInit(&t,side,h,GPU_RGBA8),"atlas allocation");
   ++count;
   auto* out=static_cast<u32*>(t.data);
   for(unsigned y=0;y<h;y++)for(unsigned x=0;x<side;x++){
    unsigned i=(y/8)*side*8+(x/8)*64+spread(x)+2*spread(y);
    if(start+y>=height){out[i]=0;continue;}
    u32 color;std::memcpy(&color,&atlas.rgba[4*((start+y)*side+x)],4);
    out[i]=__builtin_bswap32(color);
   }
   C3D_TexSetFilter(&t,GPU_LINEAR,GPU_LINEAR);
   C3D_TexSetWrap(&t,GPU_CLAMP_TO_EDGE,GPU_CLAMP_TO_EDGE);
   C3D_TexFlush(&t);
  }
  openScene();
 }
 void draw(const FrontendUiFrame& f){
  if(sceneFile)loadNext();
  const unsigned n=f.additive.size();
  require(n&&n<=kFrontendUiMaxQuads&&f.vertices.size()==4*n,"menu geometry");
  if(!frames)logline("ordered quads=%u",n);
  life46::Frame frame46;
  require(frame46.begin(C3D_FRAME_SYNCDRAW),"GPU wait");
  C3D_RenderTargetClear(top,C3D_CLEAR_ALL,0x122338ff,0);
  C3D_FrameDrawOn(top);C3D_BindProgram(&menuShader.program);
  auto* a=C3D_GetAttrInfo();AttrInfo_Init(a);
  AttrInfo_AddLoader(a,0,GPU_FLOAT,4);AttrInfo_AddLoader(a,1,GPU_FLOAT,2);
  AttrInfo_AddLoader(a,2,GPU_UNSIGNED_BYTE,4);
  auto* b=C3D_GetBufInfo();BufInfo_Init(b);BufInfo_Add(b,vertices,sizeof(Vertex),3,0x210);
  for(int i=0;i<6;i++)C3D_TexEnvInit(C3D_GetTexEnv(i));
  C3D_CullFace(GPU_CULL_NONE);C3D_DepthTest(false,GPU_ALWAYS,GPU_WRITE_COLOR);
  C3D_AlphaTest(false,GPU_ALWAYS,0);
  C3D_Mtx ortho;Mtx_OrthoTilt(&ortho,0,400,240,0,-1,1,true);
  C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER,matrix,&ortho);
  auto* e=C3D_GetTexEnv(0);
  C3D_TexEnvSrc(e,C3D_Both,GPU_TEXTURE0,GPU_PRIMARY_COLOR,GPU_PRIMARY_COLOR);
  C3D_TexEnvFunc(e,C3D_Both,GPU_MODULATE);
  unsigned used=0,first=0,last=0;
  const u64 now=svcGetSystemTick();
  if(!epoch)epoch=now;
  const unsigned frame=std::min(ready-1,unsigned(((now-epoch)*25/SYSCLOCK_ARM11)%nScene));
  for(unsigned j:{0,1,2,0,2,3}){
   const float x=(j==1||j==2)?400.f:0.f,y=j>=2?240.f:0.f;
   vertices[used++]={x,y,0,1,x*2.f,y*4.f,{255,255,255,255}};
  }
  C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_ONE,GPU_ZERO,GPU_ONE,GPU_ZERO);
  C3D_TexBind(0,&scene[frame]);
  C3D_DrawArrays(GPU_TRIANGLES,0,used);
  first=used;
  bool add=false;
  auto flush=[&](){
   if(first>=used)return;
   C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_SRC_ALPHA,add?GPU_ONE:GPU_ONE_MINUS_SRC_ALPHA,GPU_ONE,GPU_ZERO);
   C3D_TexBind(0,&tex[last]);C3D_DrawArrays(GPU_TRIANGLES,first,used-first);
   first=used;
  };
  bool bounds=true;
  for(unsigned i=0;i<n;i++){
   auto* q=&f.vertices[4*i];unsigned id=unsigned(q->v*height)/side;
   if(id>=count){bounds=false;break;}
   if(last!=id||add!=bool(f.additive[i])){flush();last=id;add=f.additive[i];}
   for(unsigned j:{0,1,2,0,2,3}){
    auto& p=q[j];const float v=p.v*height-side*id;
    if(!(v>=0&&v<tex[id].height)){bounds=false;break;}
    auto& dst=vertices[used++];
    dst={p.px,p.py,0,1,p.u*side,v*(side/float(tex[id].height)),{}};
    std::memcpy(dst.color,p.color,4);
   }
   if(!bounds)break;
  }
  if(bounds)flush();
  if(used)GSPGPU_FlushDataCache(vertices,used*sizeof(Vertex));
#ifdef SCRIPT
  usage46.sample();
#endif
  frame46.end(GX_CMDLIST_FLUSH);
  require(bounds,"atlas page crossing");
  ++frames;
#ifdef SCRIPT
  if(frames==8||frames==26){
   require(frame46.begin(C3D_FRAME_SYNCDRAW),"GPU capture wait");
   auto* p=gfxGetFramebuffer(GFX_TOP,GFX_LEFT,nullptr,nullptr);
   GSPGPU_InvalidateDataCache(p,W*H*3);
   std::memcpy(rgba.data(),p,W*H*3);frame46.end(GX_CMDLIST_FLUSH);capture(rgba.data());
  }
#endif
 }
 void close(){
  if(sceneFile){fclose(sceneFile);sceneFile=nullptr;}
  if(!initialized)return;
#ifdef SCRIPT
  logline("cmd46 ui pre-end words=%u capacity=%u",usage46.words,usage46.capacity);
#endif
  life46::finishGpu();initialized=false;top=nullptr;
  while(ready)C3D_TexDelete(&scene[--ready]);
  for(unsigned i=0;i<count;i++)C3D_TexDelete(&tex[i]);
  if(vertices)linearFree(vertices);
 }
 ~HandheldUi(){close();}
};
