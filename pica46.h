#pragma once
#include <citro3d.h>

namespace life46 {
#ifdef SCRIPT
struct CommandPeak {
 unsigned words=0,capacity=0;
 void sample(){
  if(gpuCmdBufOffset>words){
   words=gpuCmdBufOffset;capacity=gpuCmdBufSize;
  }
 }
};
#endif
// Complete an open frame even when scene preparation or submission throws.
class Frame {
 bool open=false;
public:
 Frame()=default;
 Frame(const Frame&)=delete;
 Frame& operator=(const Frame&)=delete;
 bool begin(u8 flags){
  if(open)return false;
  open=C3D_FrameBegin(flags);
  return open;
 }
 void end(u8 flags){
  if(open){C3D_FrameEnd(flags);open=false;}
 }
 ~Frame(){end(0);}
};

inline bool live(){return aptIsActive()&&!aptShouldClose()&&gspHasGpuRight();}
inline bool waitDisplay(gfxScreen_t screen){
 while(live()){
  if(!gspIsPresentPending(screen))return true;
  gspWaitForVBlank();
 }
 return false;
}

// Blocking begin waits for the command queue. An empty frame has no target.
inline bool fence(){
 if(!live()||!C3D_FrameBegin(0))return false;
 C3D_FrameEnd(GX_CMDLIST_FLUSH);
 return true;
}
inline void finishGpu(){
 // Queue exit drains outstanding commands and destroys linked screen targets.
 // Do this before retiring any game buffers, even on a failed frame begin.
 C3D_Fini();
 // On HOME -> Close VBlank may already be disabled.
 waitDisplay(GFX_TOP);
 waitDisplay(GFX_BOTTOM);
}
}
