// Grid paint is shared with the original SD archive. Bind the extra
// variants after the transfer to VRAM, before loading any customized body.
struct LampLink39 {u32 offset;u16 source,w,h;u8 actor,coat,count,rgba,cover;};
struct LampRoute39 {const char* path;u16 size,first,count;};
#include "lamp39.inc"
// readShell needs the stock descriptors even for a styled player.
// Release the dead payload only after validating both levels and shell.
static bool trimGridPaint(){
 GridPaintUsage usage;
 for(unsigned i=1;i<gridCars;++i){
  if(!usage.mark(models[i].draws,paint.size()))return false;
  for(const auto& lod:reduced[i].levels)if(!usage.mark(lod,paint.size()))return false;
 }
 for(const auto& route:lampRoutes39)if(visualDir==route.path){
  if(paint.size()!=route.size)return false;
  for(unsigned n=0;n<route.count;++n){
   const auto& link=lamps39[route.first+n];
   if(!link.actor||link.actor>=firstTraffic)continue;
   if(link.source>=route.size)return false;
   usage.used[link.source]=true;
  }
  for(unsigned i=1;i<paint.size();++i)if(!usage.used[i]&&paint[i].data){
   C3D_TexDelete(&paint[i]);paint[i]={};
  }
  return true;
 }
 return false;
}
static bool loadGridLamps39(bool styled){
 const LampRoute39* route=nullptr;
 for(const auto& r:lampRoutes39)if(visualDir==r.path){route=&r;break;}
 if(!route||paint.size()!=route->size)return false;
 ifstream images;
 unsigned paired=0;
 for(unsigned n=0;n<route->count;++n){
  const auto& l=lamps39[route->first+n];
  if(l.actor>=firstTraffic||(!l.actor&&styled))continue;
  if(l.source>=route->size||l.actor>=gridCars||paint.size()+l.count>1024)return false;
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
