#pragma once
// Replay only a plain texture-0 switch followed by one indexed draw.
// Keep real draws at both boundaries and on every other state transition.
// Learn the packet from Citro3D, verify it on a second occurrence and
// patch only the two variable fields. A different command layout opts out.
struct TextureDraw22 {
 struct Packet{
  unsigned state=0,offset=0,count=0,length=0;
  u32 data[96]{};
 };
 unique_ptr<Packet[]> entries;
 unsigned hits=0,mismatches=0,checked=0;
 bool enabled=true;
 void reset(){entries.reset();hits=checked=mismatches=0;}
 void setup(){reset();entries.reset(new(nothrow) Packet[tex.size()]);}
 bool draw(unsigned tx,unsigned n,const u16* data,u32 base){
  if(!enabled||!entries)return false;
  auto& q=entries[tx];
  if(q.state==3)return false;
  u32 address=osConvertVirtToPhys(data);
  if(address<base)return false;
  address=(address-base)|(u32(C3D_UNSIGNED_SHORT)<<31);
  if(q.state){
    q.data[q.offset]=address;q.data[q.count]=n;
#ifndef CHECK22
    if(q.state==2&&gpuCmdBufSize>=gpuCmdBufOffset+q.length){
      GPUCMD_AddRawCommands(q.data,q.length);++hits;return true;
    }
#endif
  }
  u32 start=gpuCmdBufOffset;
  C3D_TexBind(0,&tex[tx]);C3D_DrawElements(GPU_TRIANGLES,n,C3D_UNSIGNED_SHORT,data);
  const unsigned length=gpuCmdBufOffset-start;
  auto* p=gpuCmdBuf+start;
  if(length>96||length<32||(length&1)){q.state=3;return true;}
  if(!q.state){
    unsigned o=0,c=0;
    for(unsigned j=0;j+1<length;){
      const auto h=p[j+1];
      if(h==GPUCMD_HEADER(0,15,GPUREG_INDEXBUFFER_CONFIG)){q.offset=j;++o;}
      if(h==GPUCMD_HEADER(0,15,GPUREG_NUMVERTICES)){q.count=j;++c;}
      j+=2+(((h>>20)&255u)+1u)/2u*2u;
    }
    if(o!=1||c!=1||p[q.offset]!=address||p[q.count]!=n){q.state=3;return true;}
    memcpy(q.data,p,length*4);q.length=length;q.state=1;
  }else if(q.length!=length||memcmp(q.data,p,length*4)){
    q.state=3;++mismatches;
  }else{
    if(q.state==2)++hits;
    ++checked;q.state=2;
  }
  return true;
 }
} textureDraw22;
