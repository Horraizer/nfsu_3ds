#pragma once
#include "nfsu/lz4_block.h"
#include <fstream>
#include <cstdint>
namespace rimpack35 {
inline bool read(std::istream& index,std::istream& bank,unsigned key,unsigned capacityV,
                 unsigned capacityI,std::vector<unsigned char>& model,unsigned& textures){
 using Word=std::uint32_t;
 Word header[4],row[7];
 if(!index.seekg(0)||!index.read((char*)header,sizeof header)||header[0]!=0x354d4952||!header[1]||
    header[1]>512||header[2]>capacityV||header[3]>capacityI)return false;
 unsigned lo=0,hi=header[1];
 while(lo<hi){
  unsigned at=lo+(hi-lo)/2;
  if(!index.seekg(sizeof header+at*sizeof row)||!index.read((char*)row,sizeof row))return false;
  if(row[0]<key){lo=at+1;continue;}
  if(row[0]>key){hi=at;continue;}
  if(!row[1]||(row[1]&1)||row[1]>256*1024||!row[2]||row[2]>2)return false;
  auto block=[&](Word off,Word bytes,std::vector<unsigned char>& out){
   if(!bytes||bytes>272*1024||!bank.seekg(off))return false;
   std::vector<unsigned char> code(bytes);
   out.resize(row[1]);
   return bank.read((char*)code.data(),bytes)&&nfsu::expand_lz4_block(code,out);
  };
  if(!block(row[3],row[4],model))return false;
  if(row[6]){
   std::vector<unsigned char> delta;
   if(!block(row[5],row[6],delta))return false;
   for(unsigned i=0;i<row[1];i+=2){
    std::uint16_t a,b;
    std::memcpy(&a,model.data()+i,2);std::memcpy(&b,delta.data()+i,2);
    a=std::uint16_t(a+b);std::memcpy(model.data()+i,&a,2);
   }
  }
  textures=row[2];return true;
 }
 return false;
}
}
