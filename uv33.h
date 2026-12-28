// Use the original index stream for visibility tests, lighting and bounds.
// Only replace the submitted indices of batches with clipped texture coords.
static struct WideUv {
 static constexpr u32 bank=0x7ffffff0u;
 struct Page { u32 key,offset,count,vertices,groups; };
 struct Patch { u32 id,first,count,base; };
 static_assert(sizeof(Patch)==16);
 vector<u16> starts,order;
 void *data=nullptr;
 void release(){
  if(data)linearFree(data);
  data=nullptr;
  vector<u16>().swap(starts);vector<u16>().swap(order);
 }
 bool load(){
  release();
  static const Page pages[]={
#include "uv33.inc"
  };
  for(const auto& page:pages)if(page.key==roadKey){
   const size_t bytes=20*page.vertices;
   if(page.groups!=batches.size()||page.vertices>=65535)return false;
   ifstream file("romfs:/uv33.bin",ios::binary);
   if(!file.seekg(page.offset))return false;
   starts.assign(batches.size()+paving.tiles.size(),0);
   unsigned offset=0;
   for(unsigned i=0;i<page.count;i++){
    Patch patch;if(!file.read(reinterpret_cast<char*>(&patch),sizeof patch))return false;
    if(patch.id>=starts.size()||starts[patch.id])return false;
    const Batch& b=patch.id<page.groups?batches[patch.id]:paving.tiles[patch.id-page.groups];
    if(b.first!=patch.first||b.n!=patch.count||b.bank!=patch.base||
       b.bank==backdropBank||!b.n||offset+b.n>page.vertices)return false;
    starts[patch.id]=u16(offset+1);offset+=b.n;
   }
   if(offset!=page.vertices)return false;
   data=linearAlloc(bytes);
   if(!data)return false;
   if(!file.read(static_cast<char*>(data),bytes)){release();return false;}
   GSPGPU_FlushDataCache(data,bytes);
   order.resize(page.vertices);
   for(unsigned i=0;i<page.vertices;i++)order[i]=u16(i);
   careerTrace("uv33 road=%u patches=%u verts=%u",roadKey,page.count,page.vertices);
   break;
  }
  return true;
 }
 u32 select(unsigned id,u32 base,const u16*& src)const{
  if(id>=starts.size()||!starts[id])return base;
  src=order.data()+starts[id]-1;return bank;
 }
} wideUv;
