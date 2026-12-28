#pragma once
#include <cstdint>
#include <cstring>
// Keep the exact index order. A whole visibility byte covers eight triangles.
// For a sparse byte visit only set bits. Ignore high bits in the final byte.
template<class Reject>
inline unsigned copyFiltered(std::uint16_t* dst,const std::uint16_t* src,unsigned n,const std::uint8_t* bits,Reject reject){
 unsigned written=0;
 while(n>=24){
  unsigned m=*bits++;
  if(m&&reject())m=0;
  if(m==255){
   std::memcpy(dst+written,src,48);written+=24;
  }else while(m){
   unsigned k=__builtin_ctz(m);
   std::memcpy(dst+written,src+3*k,6);written+=3;
   m&=m-1;
  }
  n-=24;src+=24;++reject;
 }
 if(n){
  unsigned m=*bits & ((1u<<(n/3))-1);
  if(m&&reject())m=0;
  while(m){
   unsigned k=__builtin_ctz(m);
   std::memcpy(dst+written,src+3*k,6);written+=3;
   m&=m-1;
  }
 }
 return written;
}

struct AlwaysKeep {
 bool operator()()const{return false;}
 void operator++(){}
};
inline unsigned copyVisible(std::uint16_t* dst,const std::uint16_t* src,unsigned n,const std::uint8_t* bits){
 return copyFiltered(dst,src,n,bits,AlwaysKeep{});
}
