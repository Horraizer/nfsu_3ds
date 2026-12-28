// Optical proxy for lamp streaks. Anchor each source to the reflected lamp
// and the camera, then sample through the original wet material alpha.
extern "C" const u32 wet_shader[],wet_shader_size;
struct Glints {
 struct Light {float x,y,z,reflected;};
 vector<Light> source;
 C3D_Tex texture{};
 DVLB_s* bin=nullptr;
 shaderProgram_s program{};
 int matrix=-1,u=-1,v=-1;
 bool enabled=true,valid=false,hasPixels=false;
 std::array<float,6> last{};
 bool load(){
  valid=false;
  ifstream f(customWorld?roadDir+"roadlights.bin":"romfs:/roadlights.bin",ios::binary);
  u32 n=0;
  if(!f.read((char*)&n,4)||!n||n>1024)return false;
  source.resize(n);
  if(!f.read((char*)source.data(),n*sizeof(Light)))return false;
  bin=DVLB_ParseFile((u32*)wet_shader,wet_shader_size);
  if(!bin)return false;
  shaderProgramInit(&program);shaderProgramSetVsh(&program,&bin->DVLE[0]);
  matrix=shaderInstanceGetUniformLocation(program.vertexShader,"transform");
  u=shaderInstanceGetUniformLocation(program.vertexShader,"horizontal");
  v=shaderInstanceGetUniformLocation(program.vertexShader,"vertical");
  if(u<0||v<0||matrix<0||!C3D_TexInit(&texture,128,64,GPU_RGB565))return false;
  C3D_TexSetFilter(&texture,GPU_LINEAR,GPU_LINEAR);
  C3D_TexSetWrap(&texture,GPU_CLAMP_TO_EDGE,GPU_CLAMP_TO_EDGE);
  return true;
 }
 static int morton(int x){return (x&1)|((x&2)<<1)|((x&4)<<2);}
 bool begin(const C3D_Mtx& packed,float cx,float cy,float cz,float ax,float ay,float h){
  if(!enabled){valid=false;return false;}
  const std::array<float,6> key{cx,cy,cz,ax,ay,h};
  if(!valid||key!=last){
   last=key;valid=true;
  u16* data=(u16*)texture.data;
  bool any=false;
  for(const auto& l:source){
   float x=l.x-cx,y=l.y-cy,z=x*ax+y*ay,w=x*ay-y*ax;
   if(z<5||z>142||fabsf(w)>1.38f*z)continue;
   float elevation=(l.z-l.reflected)*.5f;
   float t=h/(elevation+h);
   float dx=64+(128.f/48)*w*t,dy=(64.f/48)*z*t;
   if(dx<1||dx>126||dy>62)continue;
   float power=clamp((142-z)/42.f,0.f,1.f)*clamp((z-6)/16.f,0.f,1.f);
   power*=clamp(1-fabsf(cz-h-.5f*(l.z+l.reflected))/(6+.09f*z),0.f,1.f);
   if(power<=0.f)continue;
   if(!any){memset(data,0,16384);any=true;}
   float inv=1.f/(1.3f+.045f*dy),extent=3.8f+.32f*dy;
   float slope=w/z*2;
   for(int py=max(1,int(dy-extent));py<min(63,int(dy+extent)+1);py++){
    float a=(py-dy)/extent;
    // The first row is rounded down. Never pack a negative lobe into RGB565.
    if(a<=-1.f||a>=1.f)continue;
    float val=(1-a*a)*power*clamp(py*.33f,0.f,1.f)*clamp((63-py)*.23f,0.f,1.f);
    float center=dx+(py-dy)*slope;
    for(int px=max(1,int(center-6));px<min(127,int(center+6)+1);px++){
     float b=(px-center)*inv;
     float q=max(0.f,1-b*b*.26f);
     int c=int(16*val*q*q*(.42f+.58f*q)+.5f);
     if(c<=0)continue;
     int i=((py>>3)*16+(px>>3))*64+2*morton(py)+morton(px);
     data[i]=max(data[i],u16((c<<11)|(int(c*1.74f)<<5)|int(c*.68f)));
    }
   }
  }
   hasPixels=any;
   if(any)C3D_TexFlush(&texture);
  }
  if(!hasPixels)return false;
  C3D_BindProgram(&program);
  C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER,matrix,&packed);
  C3D_FVUnifSet(GPU_VERTEX_SHADER,u,ay/(48*square::unit),-ax/(48*square::unit),0,.5f-(cx*ay-cy*ax)/48);
  C3D_FVUnifSet(GPU_VERTEX_SHADER,v,-ax/(48*square::unit),-ay/(48*square::unit),0,1+(cx*ax+cy*ay)/48);
  C3D_TexBind(1,&texture);
  auto e=C3D_GetTexEnv(1);C3D_TexEnvInit(e);
  C3D_TexEnvSrc(e,C3D_RGB,GPU_TEXTURE1,GPU_TEXTURE0,GPU_PREVIOUS);
  C3D_TexEnvOpRgb(e,GPU_TEVOP_RGB_SRC_COLOR,GPU_TEVOP_RGB_SRC_ALPHA,GPU_TEVOP_RGB_SRC_COLOR);
  C3D_TexEnvFunc(e,C3D_RGB,GPU_MULTIPLY_ADD);
  return true;
 }
 void end(const C3D_Mtx& packed){
  C3D_TexEnvInit(C3D_GetTexEnv(1));
  bindStatic(packed);
 }
 void release(){
  C3D_TexDelete(&texture);shaderProgramFree(&program);DVLB_Free(bin);
 }
};
static Glints glints;
