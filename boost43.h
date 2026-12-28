#pragma once
#include <cstdio>
#include <cstdint>

namespace handheld {
// The installed drift packs have an empty boost area. Both atlases use
// tiled RGBA4, 1024x512. Copy only the reserved tiles, before the GPU flush.
// The map and the BOOS trailer follow the ordinary gauge in hud.dat.
inline bool driftBoost43(std::FILE* src,void* dst,unsigned width,unsigned height){
 if(!src||!dst||width!=1024||height!=512)return false;
 constexpr long gaugeBytes=1024*512*2,mapBytes=256*256*2;
 constexpr long stride=8*1024*2,left=8*512*2,bytes=8*(992-512)*2;
 std::uint32_t tag=0;
 if(std::fseek(src,-4,SEEK_END)||std::fread(&tag,4,1,src)!=1||tag!=0x424f4f53u)return false;
 // Rows [264,400) end exactly before the drift text. Start on an 8x8 tile.
 constexpr unsigned first=264/8,last=400/8;
 if(std::fseek(src,-gaugeBytes-mapBytes-4+long(first)*stride+left,SEEK_END))return false;
 auto out=static_cast<unsigned char*>(dst);
 for(unsigned row=first;row<last;++row){
  if(row!=first&&std::fseek(src,stride-bytes,SEEK_CUR))return false;
  if(std::fread(out+row*stride+left,1,bytes,src)!=bytes)return false;
 }
 return true;
}
}
