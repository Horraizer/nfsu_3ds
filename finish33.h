#pragma once
#include "nfsu/lz4_block.h"
#include <array>
#include <cstring>
#include <vector>
#include <string>
#include <fstream>
#include <cstdint>
#ifdef SHARED41
static constexpr auto stylePath46="reward:/styles.bin";
#else
static constexpr auto stylePath46="romfs:/styles.bin";
#endif
namespace films33 {
using Word=std::uint32_t;
using Pixel=std::uint16_t;
struct Entry {const char* car;Word key,offset,size,raw;bool remap;bool extra=false;};
static const Entry* find(const std::string& car,Word key){
 static const Entry base[]={
#include "films33.inc"
 };
 static const Entry reward[]={
#include "films46.inc"
 };
 auto lookup=[&](const auto& table)->const Entry*{
 unsigned lo=0,hi=std::size(table);
 while(lo<hi){
  auto mid=(lo+hi)/2;const auto& item=table[mid];
  int order=car.compare(item.car);
  if(order==0&&item.key==key)return &item;
  if(order>0||(order==0&&item.key<key))lo=mid+1;
  else hi=mid;
 }
 return nullptr;
 };
 if(auto* match=lookup(base))return match;
 return lookup(reward);
}
using Keys=std::array<Word,20>;
// The art, paint masks and RGB weights are in linear source order. Only
// the target uses the PICA 8x8 Morton layout. Keep the existing alpha bit.
inline unsigned tile(unsigned i){
 auto z=[](unsigned v){return (v&1)|((v&2)<<1)|((v&4)<<2);};
 unsigned x=i&511,y=i>>9;
 return ((y>>3)*64+(x>>3))*64+2*z(y)+z(x);
}
inline Pixel shade(Pixel dest,Word src,const Word* colors){
 const unsigned a=src>>24;
 Word rgb=dest&1;
 for(unsigned k=0;k<3;k++){
  const unsigned shift=11-5*k;
  unsigned v=(src>>(8*k))&255;
  if(colors){
   v=0;
   for(unsigned t=0;t<3;t++){
    auto weight=(src>>(8*t))&255;
    v+=weight*((colors[t]>>(8*k))&255)/255;
   }
   if(v>255)v=255;
  }
  if(a<128){
   unsigned old=(dest>>shift)&31;
   old=(old<<3)|(old>>2);
   v=((v*a)>>7)+((old*(128-a))>>7);
  }
  rgb|=(v>>3)<<shift;
 }
 return Pixel(rgb);
}
inline bool draw(std::ifstream& in,const Entry& row,Pixel* out,const Word* colors){
 if(!row.size||!row.raw||(row.raw&3)||row.raw>2097152||row.size>2097152)return false;
 std::vector<unsigned char> code(row.size),raw(row.raw);
 if(!in.seekg(row.offset)||!in.read((char*)code.data(),code.size())||!nfsu::expand_lz4_block(code,raw))return false;
 unsigned pos=0,i=0;
 auto get=[&](){Word value;std::memcpy(&value,raw.data()+pos,4);pos+=4;return value;};
 while(pos<row.raw){
  Word codeWord=get(),kind=codeWord>>30,n=codeWord&0x3fffffff;
  if(!n||kind==3||n>262144-i)return false;
  if(!kind){i+=n;continue;}
  if((kind==1?1:n)>(row.raw-pos)/4)return false;
  const auto same=kind==1?get():0;
  while(n--){
   auto c=kind==1?same:get();
   const unsigned at=tile(i++);
   out[at]=shade(out[at],c,row.remap?colors:nullptr);
  }
 }
 return i==262144;
}
}
