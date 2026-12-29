#pragma once
#include <cmath>
#include <cstdint>

// All eight shared41 Drift openings share one root-motion track. Its
// terminal signed distance is verified against opening.bin in world_stream.py.
// Only offset a fresh presentation copy, including on skip or repeated views.
inline constexpr double driftTravel46=7.352715905905427;
template<class Wheels,class Animation>
inline void releasedDriftWheels46(const Wheels& wheels,const Animation& base,Animation& shown){
 for(unsigned i=0;i<4;++i){
  const double radius=wheels[i].radius;
  if(radius>0)shown.wheel_phase[i]=std::remainder(
   base.wheel_phase[i]+driftTravel46/radius,6.28318530717958647692);
 }
}

// Only additional console roads decode directly into u16 visibility IDs.
// Bound their resident table to 8 MiB. The base world keeps its u32 cap.
#ifdef NFSU_3DS_EDITION
inline constexpr unsigned maxRoadBatches54=40960;
static_assert(maxRoadBatches54<=65535);
#endif
inline constexpr bool validWorldCounts(unsigned batches,unsigned calls,bool custom){
#ifdef NFSU_3DS_EDITION
 if(custom)return batches<=maxRoadBatches54&&calls<=4194304;
#else
 (void)custom;
#endif
 return batches<=30000&&calls<=3000000;
}

// Validate before either the compact CPU path or direct PICA fallback.
template<class B>
inline bool validWorldBatch(const B& b,const std::uint16_t* elements,unsigned count,unsigned vertices){
 if(!b.n||b.n%3||b.first>=count||b.n>count-b.first||b.bank>=vertices)return false;
 const unsigned available=vertices-b.bank;
 for(unsigned j=0;j<b.n;++j)if(elements[b.first+j]>=available)return false;
 return true;
}

// Preserve slot numbering, shared environment, lamp sources and brake pairs.
struct GridPaintUsage {
 bool used[1024]={true};
 template<class Draws> bool mark(const Draws& draws,unsigned size){
  for(const auto& b:draws){
   const unsigned slot=b.tex%1024;
   if(slot>=size)return false;
   used[slot]=true;
   if(((b.bank>>4)&15)==6){
    if(slot+1>=size||slot+1>=1024)return false;
    used[slot+1]=true;
   }
  }
  return true;
 }
};

// The tilted projection includes pitch, roll and the current cinematic lens.
// Only reject a coarse miss on strict separation from an actual side plane.
struct RoadFrustum {
 struct Plane {float x,y,z,w,length;};
 Plane sides[4];
 template<class Matrix> explicit RoadFrustum(const Matrix& m){
  for(int j=0;j<4;++j){
   const auto& w=m.r[3];const auto& v=m.r[j/2];const float s=j%2?1.f:-1.f;
   auto& p=sides[j];
   p.x=w.x+s*v.x;p.y=w.y+s*v.y;p.z=w.z+s*v.z;p.w=w.w+s*v.w+1.5f;
   p.length=std::sqrt(p.x*p.x+p.y*p.y+p.z*p.z);
  }
 }
 bool outside(float x,float y,float z,float radius)const{
  for(const auto& p:sides)
   if(p.x*x+p.y*y+p.z*z+p.w< -(radius+.25f)*p.length)return true;
  return false;
 }
};
