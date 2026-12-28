#pragma once
struct EventCard {
 char title[240],route[240],message[240];
 inline static C3D_Tex image{};
 inline static const EventCard* resident=nullptr;
 unsigned asset=0;
 static bool init(){
  if(!C3D_TexInit(&image,256,256,GPU_RGB565))return false;
  C3D_TexSetFilter(&image,GPU_LINEAR,GPU_LINEAR);
  C3D_TexSetWrap(&image,GPU_CLAMP_TO_EDGE,GPU_CLAMP_TO_EDGE);
  resident=nullptr;
  return true;
 }
 bool load(FILE* f,unsigned id){
  auto label=[&](char* target){return fread(target,240,1,f)==1&&target[0]&&!target[239];};
  return fread(&asset,sizeof asset,1,f)==1&&asset==id&&label(title)&&label(route)&&label(message);
 }
 void draw(bool briefing){
  // Keep the metadata in memory. Stream only the chosen map after the fence.
  if(resident!=this){
   auto name="romfs:/event"+to_string(asset)+".dat";
   FILE* f=fopen(name.c_str(),"rb");
   bool ok=f&&!fseek(f,720,SEEK_SET)&&fread(image.data,2,256*256,f)==256*256;
   if(f)fclose(f);
   if(!ok){resident=nullptr;return;}
   C3D_TexFlush(&image);resident=this;
  }
  unsigned first=overlay.used;
  overlay.rect(0,0,400,240,rgb(6,20,33),rgb(13,43,61),rgb(4,15,27),rgb(8,25,39));
  const unsigned side=briefing?134:190;
  overlay.colors(first);first=overlay.used;
  for(int i:{0,1,2,0,2,3}){
   unsigned x=i==1||i==2,y=i>=2;
   overlay.vertex(6+x*side,40+y*side,x,y,(const u8*)&white);
  }
  overlay.batch(image,first);
 }
};
static EventCard cards[sizeof(league::slots)/sizeof(league::slots[0])];
static EventCard& currentCard(unsigned id,unsigned stage){
 const auto slot=league::find(id,stage);
 return cards[slot?slot-league::slots:0];
}
