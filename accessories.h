#include "rimpack35.h"
// PICA reads base and dynamic geometry through the same vertex descriptor.
// Changes run behind the preview fence or before the first race frame.
static string shopAsset(const char* name){return "romfs:/shop/"+playerName+"/"+name;}
static bool rims(MeshCar& m,u32 key){
 if(m.rimKey==key)return true;
 m.wheels.clear();m.rimKey=0;
 if(!key)return true;
 ifstream f(shopAsset("wheels.bin"),ios::binary);
 ifstream bank("romfs:/hubs35.bin",ios::binary);
 vector<unsigned char> model;
 unsigned textures=0;size_t off=0;
 if(!rimpack35::read(f,bank,key,MeshCar::addV,MeshCar::addI,model,textures))return false;
 auto read=[&](void* p,size_t n){
  if(n>model.size()-off)return false;
  memcpy(p,model.data()+off,n);off+=n;return true;
 };
 u32 h[4];
 {
  for(unsigned i=0;i<textures;++i){
   auto& t=paint[m.rimOffset+i];
   if(!read(h,12)||h[2]>1)return false;
   for(unsigned j=0;j<2;++j)if(h[j]<8||h[j]>128||(h[j]&(h[j]-1)))return false;
   auto fmt=h[2]?GPU_RGBA4:GPU_RGBA5551;
   if(t.data&&(t.width!=h[0]||t.height!=h[1]||t.fmt!=fmt)){C3D_TexDelete(&t);t={};}
   if(!t.data&&!C3D_TexInit(&t,h[0],h[1],fmt))return false;
   if(!read(t.data,h[0]*h[1]*2))return false;
   C3D_TexSetFilter(&t,GPU_LINEAR,GPU_LINEAR);
   C3D_TexSetWrap(&t,GPU_REPEAT,GPU_REPEAT);C3D_TexFlush(&t);
  }
  if(!read(h,12)||!h[0]||h[0]>MeshCar::addV||!h[1]||h[1]>MeshCar::addI||!h[2]||h[2]>32||48>model.size()-off)return false;
  off+=48;
  m.wheels.resize(h[2]);
  unsigned cursor=0,mask=0;
  for(auto& b:m.wheels){
   if(!read(&b,16)||b.first!=cursor||!b.n||b.n%3||b.n>h[1]-cursor||b.tex>=4096||
      b.tex%1024>=textures||b.bank%16<1||b.bank%16>4)return false;
   mask|=1<<(b.bank%16);b.tex+=m.rimOffset;b.first+=m.indexCount;cursor+=b.n;
  }
  auto v=m.vertices+m.vertexCount*20;auto ix=m.indices+m.indexCount;
  if(mask!=30||cursor!=h[1]||!read(v,h[0]*20)||!read(ix,h[1]*2)||off!=model.size())return false;
  for(unsigned i=0;i<h[1];++i){if(ix[i]>=h[0])return false;ix[i]+=m.vertexCount;}
  if(R_FAILED(GSPGPU_FlushDataCache(v,h[0]*20))||R_FAILED(GSPGPU_FlushDataCache(ix,h[1]*2)))return false;
  m.rimKey=key;return true;
 }
}
static bool underglow(MeshCar& m,u32 key){
 if(key==m.lightKey)return true;
 u16 color=light33::lookup(116,key)?0xfff0:0;
 m.lightKey=0;
 if(!color)return true;
 auto& t=paint[m.rimOffset+2];
 if(!t.data&&!C3D_TexInit(&t,64,128,GPU_RGBA4))return false;
 auto p=static_cast<u16*>(t.data);
 auto z=[](int i){return (i&1)|((i&2)<<1)|((i&4)<<2);};
 for(int y=0;y<128;++y)for(int x=0;x<64;++x){
  float u=(x+.5f)/64.f,v=(y+.5f)/128.f;
  float dx=fabsf((u-.5f)*(showcase?2.42f:7.5f));
  float dy=fabsf(showcase?(v-.5f)*5.15f:v*18-4);
  float a=clamp(1.12f-fabsf(dx-.86f)*1.4f,0.f,1.f)*clamp(1.9f-dy,0.f,1.f);
  float b=clamp(1.f-fabsf(dy-1.85f)*1.35f,0.f,1.f)*clamp(1.43f-dx,0.f,1.f);
  float edge=clamp(min(min(u,1-u),min(v,1-v))*14,0.f,1.f);
  p[((y>>3)*8+(x>>3))*64+2*z(y)+z(x)]=color|unsigned(12*edge*max(a*a,b*b)+.5f);
 }
 C3D_TexSetFilter(&t,GPU_LINEAR,GPU_LINEAR);C3D_TexSetWrap(&t,GPU_CLAMP_TO_EDGE,GPU_CLAMP_TO_EDGE);
 C3D_TexFlush(&t);m.lightKey=key;return true;
}
static bool vinyl(u16* out,u32 key){
 if(!key)return true;
 const auto path=key==3417793767u?string("vinyl.bin"):"v"+to_string(key)+".bin";
 ifstream f(shopAsset(path.c_str()),ios::binary);u32 h[2];
 if(!f.read((char*)h,8)||h[0]!=key||h[1]>512*512)return false;
 u16 block[3*256];
 while(h[1]){
  auto n=min<u32>(h[1],256);h[1]-=n;
  if(!f.read((char*)block,n*6))return false;
  for(unsigned i=0;i<3*n;i+=3){
   if(block[i+1]>=4)return false;
   out[block[i]+65536*block[i+1]]=block[i+2];
  }
 }
 return true;
}

