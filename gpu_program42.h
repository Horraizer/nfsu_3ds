#pragma once
#include <citro3d.h>

// C3D_Fini drops the queue, but Citro3D 1.7.1 still compares the last
// vertex program on the next bind. Keep both the program address and
// its decoded DVLB alive across menu, garage and race renderer restarts.
// Only the three immutable shader binaries use this process lifetime.
class GpuProgram42 {
 DVLB_s* binary=nullptr;
 bool initialized=false;
public:
 shaderProgram_s program{};
 GpuProgram42()=default;
 GpuProgram42(const GpuProgram42&)=delete;
 GpuProgram42& operator=(const GpuProgram42&)=delete;
 bool load(const u32* bytes,u32 size){
  if(binary)return initialized&&program.vertexShader;
  binary=DVLB_ParseFile(const_cast<u32*>(bytes),size);
  if(!binary||!binary->numDVLE||!binary->DVLE)return false;
  initialized=R_SUCCEEDED(shaderProgramInit(&program));
  return initialized&&R_SUCCEEDED(shaderProgramSetVsh(&program,&binary->DVLE[0]))&&program.vertexShader;
 }
 ~GpuProgram42(){
  if(initialized)shaderProgramFree(&program);
  if(binary)DVLB_Free(binary);
 }
};
