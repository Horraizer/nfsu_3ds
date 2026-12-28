#pragma once
#include "nfsu/race_hud.h"
#include <algorithm>

// Shared 41 road packs lack five letters of the elimination message in
// Conduit 38. Use the complete Conduit 14 run with the same animation and
// backing. Restore atlas metadata before the next pass (including retry).
inline void finishHud(nfsu::RaceHudAtlas& atlas,double seconds,nfsu::RaceHudFrame& frame,
                      std::string_view message){
 constexpr std::string_view knockout="You were knocked out!";
 auto draw=[&]{nfsu::build_race_over_frame(atlas,seconds,800,480,frame,message);};
 if(message!=knockout||std::all_of(message.begin(),message.end(),[&](unsigned char c){
     return atlas.lap_fonts[1][c].advance>0;})){
  draw();return;
 }
 auto swapFonts=[&]{
  atlas.lap_fonts[0].swap(atlas.lap_fonts[1]);
  std::swap(atlas.lap_font_heights[0],atlas.lap_font_heights[1]);
 };
 // Disable the large font's pair offsets for this run. Restore in reverse
 // order since repeated letter pairs can refer to the same table entry.
 std::array<std::int8_t,knockout.size()> saved{};
 auto pair=[&](size_t i)->std::int8_t&{
  return atlas.finish_kerning[unsigned(message[i])][i?unsigned(message[i-1]):0];
 };
 for(size_t i=0;i<message.size();++i){saved[i]=pair(i);pair(i)=0;}
 swapFonts();draw();swapFonts();
 for(size_t i=message.size();i>0;--i)pair(i-1)=saved[i-1];
 const float scale=atlas.lap_font_heights[1]/std::max(1.f,atlas.lap_font_heights[0]);
 // Quad zero is the animated black backing. Text is centered at (400,243).
 for(size_t i=4;i<4*frame.quads;++i){
  auto& v=frame.vertices[i];
  v.px=400+(v.px-400)*scale;v.py=243+(v.py-243)*scale;
 }
}
