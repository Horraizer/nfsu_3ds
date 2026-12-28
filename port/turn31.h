// Geometry is shared across directions. The patch stores only the
// direction-filtered instances and the placements transformed by flag 0x400.
struct DirectionScene31 {
 vector<u8> hidden;
 vector<Batch> parts;
 vector<C3D_Tex> images;
 u8* buffer=nullptr;
 u16* indices=nullptr;
 unsigned active=0;
 void release(){
  active=0;hidden.clear();parts.clear();
  for(auto& t:images)if(t.data)C3D_TexDelete(&t);
  images.clear();
  if(buffer)linearFree(buffer);
  buffer=nullptr;indices=nullptr;
 }
 bool readFile(unsigned key,unsigned direction){
  ifstream f("romfs:/dir31/"+to_string(key)+".bin",ios::binary);
  u32 h[8];
  if(!f.read((char*)h,sizeof h)||h[0]!=0x31335244||h[1]!=key||h[2]!=direction||
     !h[3]||h[3]>batches.size()||!h[4]||h[4]>4096||!h[5]||h[5]>32||
     !h[6]||h[6]>65535||!h[7]||h[7]>100000)return false;
  hidden.assign(batches.size(),0);
  for(unsigned i=0;i<h[3];i++){
   u16 j;
   if(!f.read((char*)&j,sizeof j)||j>=hidden.size()||hidden[j]||paving.surface[j])return false;
   hidden[j]=1;
  }
  parts.resize(h[4]);
  if(!f.read((char*)parts.data(),parts.size()*sizeof(Batch)))return false;
  unsigned end=0;
  for(auto& b:parts){
   if(b.first!=end||!b.n||b.n%3||b.n>h[7]-end||b.tex>=h[5]||b.bank>3||!(b.r>=0&&b.r<200))return false;
   end+=b.n;
  }
  if(end!=h[7])return false;
  const unsigned bytes=h[6]*16+h[7]*2;
  buffer=(u8*)linearAlloc(bytes+128);
  if(!buffer)return false;
  indices=(u16*)(buffer+h[6]*16);
  images.resize(h[5]);
  for(auto& t:images){
   u32 texinfo[3];
   if(!f.read((char*)texinfo,sizeof texinfo))return false;
   auto w=texinfo[0],y=texinfo[1];
   if(w<8||w>64||y<8||y>64||(w&(w-1))||(y&(y-1))||texinfo[2]>1||
     !C3D_TexInit(&t,w,y,texinfo[2]?GPU_RGBA4:GPU_RGBA5551))return false;
   if(!f.read((char*)t.data,w*y*2))return false;
   C3D_TexSetFilter(&t,GPU_LINEAR,GPU_LINEAR);
   C3D_TexSetWrap(&t,GPU_REPEAT,GPU_REPEAT);
   C3D_TexFlush(&t);
  }
  if(!f.read((char*)buffer,bytes))return false;
  for(unsigned j=0;j<h[7];j++)if(indices[j]>=h[6])return false;
  GSPGPU_FlushDataCache(buffer,bytes);
  return true;
 }
 bool select(unsigned key,unsigned dir){
  bool alternate=false;
  for(auto& slot:league::slots)if(slot.event&&slot.road==key){alternate=slot.direction!=dir;break;}
  unsigned desired=alternate?key:0;
  if(desired==active)return true;
  release();
  if(!alternate)return true;
  if(!readFile(key,dir)){release();return false;}
  active=key;
  return true;
 }
 void draw(bool transparent,const C3D_Mtx& matrix,float cx,float cy,float cz,float ax,float ay,float edge,float pitch){
  if(!active)return;
  unsigned pass=~0u,texture=~0u;
  const float slack=sqrtf(1+edge*edge)+.035f;
  for(auto& b:parts){
   // This small stream has one vertex bank. b.bank holds the material pass.
   if((b.bank>=2)!=transparent)continue;
   const float x=b.x-cx,y=b.y-cy,d=x*ax+y*ay;
   if(d< -b.r||d>428+b.r||fabsf(x*ay-y*ax)>edge*d+slack*b.r+1.7f||
      fabsf(b.z-cz-pitch*d)>.67f*edge*d+slack*b.r+2.5f)continue;
   if(pass==~0u){
    bindStatic(matrix);
    auto buf=C3D_GetBufInfo();BufInfo_Init(buf);
    BufInfo_Add(buf,buffer,16,3,0x210);
   }
   if(pass!=b.bank){
    pass=b.bank;
    C3D_AlphaTest(pass==1,GPU_GREATER,90);
    C3D_DepthTest(true,GPU_GEQUAL,pass<2?GPU_WRITE_ALL:GPU_WRITE_COLOR);
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,pass<2?GPU_ONE:GPU_SRC_ALPHA,
      pass<2?GPU_ZERO:(pass==3?GPU_ONE:GPU_ONE_MINUS_SRC_ALPHA),GPU_ONE,GPU_ZERO);
   }
   if(texture!=b.tex){texture=b.tex;C3D_TexBind(0,&images[texture]);}
   C3D_DrawElements(GPU_TRIANGLES,b.n,C3D_UNSIGNED_SHORT,indices+b.first);
   ++cost.draws;cost.tris+=b.n/3;
  }
 }
};
static DirectionScene31 direction31;
