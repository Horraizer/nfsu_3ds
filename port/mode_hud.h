#pragma once
// No library types or pointer fields cross between the exporter and the ARM reader.
namespace handheld {
template<bool write> struct Stream {
 FILE* f;
 template<class T>bool data(T& x) {
  static_assert(std::is_trivially_copyable_v<T>);
  if constexpr(write)return fwrite(&x,sizeof x,1,f)==1;
  return fread(&x,sizeof x,1,f)==1;
 }
 bool text(std::string& s){
  unsigned n=s.size();if(!data(n)||n>4096)return false;
  if constexpr(!write)s.resize(n);
  if constexpr(write)return fwrite(s.data(),1,n,f)==n;
  return fread(s.data(),1,n,f)==n;
 }
 template<class T>bool list(std::vector<T>& v,unsigned limit){
  unsigned n=v.size();if(!data(n)||n>limit)return false;
  if constexpr(!write)v.resize(n);
  return true;
 }
 bool obj(nfsu::RaceDragHudObject& o){
  return text(o.name)&&text(o.text)&&data(o.type)&&data(o.font)&&data(o.justification)&&
   data(o.transform)&&data(o.parent_transform)&&data(o.position)&&data(o.pivot)&&
   data(o.depth)&&data(o.width)&&data(o.height)&&data(o.uv)&&data(o.texture)&&data(o.color);
 }
 bool anim(std::vector<nfsu::DriftHudAnimation>& v){
  if(!list(v,512))return false;
  for(auto& a:v){
   if(!text(a.object)||!text(a.state)||!data(a.duration)||!data(a.return_to_init)||!list(a.channels,64))return false;
   for(auto& c:a.channels){
    if(!data(c.kind)||!data(c.target)||!data(c.duration)||!data(c.loop)||!data(c.base)||!list(c.keys,512))return false;
    for(auto& k:c.keys)if(!data(k.tick)||!data(k.value))return false;
   }
  }
  return true;
 }
 bool io(nfsu::RaceHudAtlas& a,bool drag){
  unsigned key=0x37445548;
  if(!data(key)||key!=0x37445548||!data(a.height)||a.height!=(drag?1024u:512u)||
     !data(a.map)||!data(a.lap_fonts)||!data(a.lap_font_heights)||!data(a.finish_kerning)||
     !data(a.countdown_ready)||!data(a.boost_ready)||!data(a.lap_ready)||!data(a.drift_ready)||
     !obj(a.countdown)||!obj(a.drift_comment)||!anim(a.drift_animations)||!anim(a.drag_animations)||
     !data(a.drag_rpm_angles)||!list(a.drag_objects,512))return false;
  for(auto& o:a.drag_objects)if(!obj(o))return false;
  for(auto& x:a.drag_shift_labels)if(!text(x))return false;
  for(auto& x:a.drag_failure_labels)if(!text(x))return false;
  for(auto& x:a.drag_finish_places)if(!text(x))return false;
  return text(a.drag_finish_time)&&(drag?!a.drag_objects.empty():a.drift_ready&&!a.drift_animations.empty());
 }
};
}
