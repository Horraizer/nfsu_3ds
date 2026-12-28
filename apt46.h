#pragma once
#include <3ds.h>

namespace life46 {
// libctru links this address into its hook chain until aptUnhook.
class Hook {
 aptHookCookie cookie{};
 bool linked=false;
public:
 Hook()=default;
 Hook(const Hook&)=delete;
 Hook& operator=(const Hook&)=delete;
 void attach(aptHookFn fn,void* arg){
  reset();
  aptHook(&cookie,fn,arg);linked=true;
 }
 void reset(){
  if(linked){aptUnhook(&cookie);linked=false;}
 }
 ~Hook(){reset();}
};

// HOME and sleep can overlap. Only pause on the first and resume on the last.
class Suspension {
 unsigned mask=0;
public:
 bool paused()const{return mask!=0;}
 bool change(APT_HookType event){
  const bool before=paused();
  switch(event){
   case APTHOOK_ONSUSPEND:mask|=1;break;
   case APTHOOK_ONRESTORE:mask&=~1u;break;
   case APTHOOK_ONSLEEP:mask|=2;break;
   case APTHOOK_ONWAKEUP:mask&=~2u;break;
   default:return false;
  }
  return before!=paused();
 }
};
}
