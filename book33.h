#pragma once
#include "nfsu/lz4_block.h"
#include "finish33.h"
struct Book33 {
 struct Layer{u32 key,model,offset,length;};
 static inline constexpr Layer catalog[]={
 #include "book33.inc"
 };
 C3D_Tex page[2]{};
 nfsu::FrontendBrowserCamera camera;
 bool active=false;
 u32 index=~0u,seed=0;
 void clear(){
  active=false;index=~0u;
  for(auto& t:page)if(t.data){C3D_TexDelete(&t);t={};}
 }
 bool layer(ifstream& in,unsigned side,u32 key,u32 model){
  for(const auto& item:catalog)if(item.key==key&&item.model==model){
#ifdef NFSU_3DS_EDITION
   std::uint32_t span[2];
   if(!archive54::span(in,"BK54",std::size(catalog),unsigned(&item-catalog),span)||
      span[1]>256*256*2+4096)return false;
   const auto offset=span[0],length=span[1];
#else
   const auto offset=item.offset,length=item.length;
#endif
   vector<u8> data(length),pixels(256*256*2);
   if(!in.seekg(offset)||!in.read((char*)data.data(),data.size())||
      !nfsu::expand_lz4_block(data,pixels))return false;
   auto& t=page[side];
   if(!C3D_TexInit(&t,256,256,GPU_RGBA4))return false;
   C3D_TexSetFilter(&t,GPU_NEAREST,GPU_NEAREST);
   memcpy(t.data,pixels.data(),pixels.size());C3D_TexFlush(&t);
   return true;
  }
  return false;
 }
 bool select(const nfsu::CareerMagazine* cover){
  if(!cover&&index==~0u)return true;
  if(cover&&cover->index==index&&seed==cover->seed)return true;
  if(active&&!fenceGrid())return false;
  clear();
  if(!cover)return true;
  nfsu::CareerMagazineRecipe recipe;
  string error;
  auto state=cover->seed;
  ifstream in("romfs:/book33.bin",ios::binary);
  if(campaign.catalog.magazines().make(nfsu::CareerMagazineCatalog::key(cover->index),state,recipe,error)&&
     layer(in,0,recipe.background,~0u)&&layer(in,1,recipe.front,recipe.chick)){
   camera.magazine(recipe.camera);active=true;
  }else{clear();careerTrace("cover fallback %u",cover->index);}
  index=cover->index;seed=cover->seed;
  return true;
 }
 void draw(unsigned side){
  overlay.begin(false);
  auto first=overlay.used;
  const u32 tint=0xffffffff;
  for(int i:{0,1,2,0,2,3}){
   int x=i==1||i==2,y=i>=2;
   overlay.vertex(104+192*x,240*y,192*x/256.f,240*y/256.f,(const u8*)&tint);
  }
  overlay.batch(page[side],first);
  if(side){
   first=overlay.used;
   for(float x:{0.f,296.f})overlay.rect(x,0,104,240,0xff000000,0xff000000,0xff000000,0xff000000);
   overlay.colors(first);
  }
 }
};
static Book33 book33;
