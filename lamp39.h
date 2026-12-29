// Grid paint is shared with the original SD archive. Bind the extra
// variants after the transfer to VRAM, before loading any customized body.
struct LampLink39 {u32 offset;u16 source,w,h;u8 actor,coat,count,rgba,cover;};
struct LampRoute39 {const char* path;u16 size,first,count;};
#include "lamp39.inc"
// Both the paint reclamation pass and the lens binder must use the same
// source slots. Read only the current route from the console directory.
struct LampSelection39 {
 LampLink39 links[8];
 unsigned count=0,size=0;
 bool load(ifstream& images){
  for(const auto& route:lampRoutes39)if(visualDir==route.path){
   count=route.count;size=route.size;
   if(count>std::size(links)||route.first+count>std::size(lamps39))return false;
   std::copy_n(lamps39+route.first,count,links);
#ifdef NFSU_3DS_EDITION
   struct Record {u32 offset;u16 source,w,h;u8 count,rgba;};
   struct Footer {u32 links,routes;char tag[4];} footer;
   static_assert(sizeof(Record)==12&&sizeof(Footer)==12);
   constexpr auto records=sizeof(Record)*std::size(lamps39);
   constexpr auto directory=records+2*std::size(lampRoutes39)+sizeof(Footer);
   images.open("romfs:/lamp39.bin",ios::binary|ios::ate);
   const std::streamoff length=images.tellg();
   if(length<std::streamoff(directory)||length>0x7fffffff||!images.seekg(length-12)||
      !images.read(reinterpret_cast<char*>(&footer),sizeof footer)||
      std::memcmp(footer.tag,"LM54",4)||footer.links!=std::size(lamps39)||
      footer.routes!=std::size(lampRoutes39))return false;
   const unsigned start=unsigned(length)-directory;
   u16 slots=0;
   if(!images.seekg(start+records+2*(&route-lampRoutes39))||
      !images.read(reinterpret_cast<char*>(&slots),2)||
      !images.seekg(start+route.first*sizeof(Record)))return false;
   size=slots;
   const auto valid=[](unsigned n){return n>=8&&n<=1024&&!(n&(n-1));};
   for(unsigned i=0;i<count;++i){
    Record r;
    if(!images.read(reinterpret_cast<char*>(&r),sizeof r)||r.source>=size||
       !valid(r.w)||!valid(r.h)||r.count<1||r.count>2||r.rgba>1||
       r.offset>start||r.count*(12u+2u*r.w*r.h)>start-r.offset)return false;
    auto& l=links[i];
    l.offset=r.offset;l.source=r.source;l.w=r.w;l.h=r.h;l.count=r.count;l.rgba=r.rgba;
   }
#endif
   return size&&size<=1024&&size==paint.size();
  }
  return false;
 }
};
// readShell needs the stock descriptors even for a styled player.
// Release the dead payload only after validating both levels and shell.
static bool trimGridPaint(){
 GridPaintUsage usage;
 for(unsigned i=1;i<gridCars;++i){
  if(!usage.mark(models[i].draws,paint.size()))return false;
  for(const auto& lod:reduced[i].levels)if(!usage.mark(lod,paint.size()))return false;
 }
 ifstream images;
 LampSelection39 route;
 if(!route.load(images))return false;
 for(unsigned n=0;n<route.count;++n){
  const auto& link=route.links[n];
  if(!link.actor||link.actor>=firstTraffic)continue;
  if(link.source>=route.size)return false;
  usage.used[link.source]=true;
 }
 for(unsigned i=1;i<paint.size();++i)if(!usage.used[i]&&paint[i].data){
  C3D_TexDelete(&paint[i]);paint[i]={};
 }
 return true;
}
static bool loadGridLamps39(bool styled){
 ifstream images;
 LampSelection39 route;
 if(!route.load(images))return false;
 unsigned paired=0;
 for(unsigned n=0;n<route.count;++n){
  const auto& l=route.links[n];
  if(l.actor>=firstTraffic||(!l.actor&&styled))continue;
  if(l.source>=route.size||l.actor>=gridCars||paint.size()+l.count>1024)return false;
  const auto& old=paint[l.source];
  const auto format=l.rgba?GPU_RGBA4:GPU_RGBA5551;
  if(old.width!=l.w||old.height!=l.h||old.fmt!=format)return false;
  if(!images.is_open())images.open("romfs:/lamp39.bin",ios::binary);
  if(!images.seekg(l.offset))return false;
  unsigned slot=paint.size();
  paint.resize(slot+l.count);
  for(unsigned i=0;i<l.count;++i){
   u32 h[3];auto& t=paint[slot+i];
   if(!images.read((char*)h,12)||h[0]!=l.w||h[1]!=l.h||h[2]!=l.rgba)return false;
   if(!C3D_TexInit(&t,l.w,l.h,format)||!images.read((char*)t.data,l.w*l.h*2))return false;
   C3D_TexSetFilter(&t,GPU_LINEAR,GPU_LINEAR);
   C3D_TexSetWrap(&t,GPU_REPEAT,GPU_REPEAT);
   C3D_TexFlush(&t);
  }
  auto bindLens=[&](vector<Batch>& batches){
   unsigned uses=0;
   for(auto& b:batches){
    if(b.tex%1024!=l.source||((b.bank>>4)&15)!=l.coat)continue;
    b.tex=b.tex-l.source+slot;
    b.bank=(b.bank&~240u)|(l.count==2?96u:l.cover?32u:0u);
    ++uses;
   }
   return uses;
  };
  if(!bindLens(models[l.actor].draws))return false;
  if(l.actor){
   auto& levels=reduced[l.actor].levels;
   unsigned nearCount=bindLens(levels[0]),farCount=bindLens(levels[1]);
   // An accessory (wing lamp or overlay) may not exist in a reduced mesh.
   // The main lens is retained independently of those optional surfaces.
   if(l.count==2&&l.coat==2&&!nearCount)return false;
   if(l.count==2&&l.coat==2&&nearCount&&!farCount){
    // Restore primary lenses only. A separate spoiler surface can be
    // absent together with its wing in the distant model.
    // Both reduced levels share their vertex and index buffers. Retain
    // just the missing lens, without substituting the whole closer car.
    for(const auto& b:levels[0])if(b.tex%1024==slot)levels[1].push_back(b);
   }
  }
  paired+=l.count==2;
 }
#ifdef FLEET_TEST35
 careerTrace("grid39 lamps=%u free=%u",paired,linearSpaceFree());
#endif
 return true;
}
