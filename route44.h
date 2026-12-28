#pragma once
#include <algorithm>
// Coordinates and both marker percentages are in driving direction, even
// for reverse courses. Only loop tracks wrap progress every lap.
inline float routeBar44(float fraction,float start,float finish,bool open,int lap,bool finished){
 if(finished)return 1.f;
 if(open){
  if(finish<start){
   if(fraction<(start+finish)*.5f)fraction+=1.f;
   finish+=1.f;
  }
  return finish>start?std::clamp((fraction-start)/(finish-start),0.f,1.f):0.f;
 }
 if(lap<0)return 0.f;
 float pct=fraction-start;
 if(pct<0)pct+=1.f;
 return std::clamp(pct,0.f,1.f);
}
