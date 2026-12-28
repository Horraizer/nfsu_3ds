// Smaller levels are prepared offline. Existing SD files remain compatible.
// No per-frame texture reconfiguration, additional batches or distance tests.
struct LeafLevels {
 struct Entry {u32 id,width,height,bytes,striped;};
 ifstream file;
 vector<Entry> table;
 unsigned cursor=0,used=0,extra=0;
 void open(unsigned count){
  file.open("romfs:/leaf.bin",ios::binary);
  u32 head[4];
  if(!file.read((char*)head,sizeof head)||head[0]!=0x3250494d||head[1]!=count||
     !head[2]||head[2]>count||head[3]>512*1024)return;
  vector<Entry> tmp(head[2]);
  if(!file.read((char*)tmp.data(),tmp.size()*sizeof(Entry)))return;
  unsigned sum=0;
  for(unsigned i=0;i<tmp.size();++i){
   const auto& e=tmp[i];auto w=e.width,h=e.height;
   if(e.striped>1||e.id>=count||(i&&tmp[i-1].id>=e.id)||w<16||h<16||w>128||h>128||
      (w&(w-1))||(h&(h-1)))return;
   unsigned b=w*h*2;
   if(e.bytes!=C3D_TexCalcTotalSize(b,C3D_TexCalcMaxLevel(w,h))-b)return;
   sum+=e.bytes;
  }
  if(sum==head[3])table.swap(tmp);
 }
 void upgrade(unsigned id,C3D_Tex& t){
  if(cursor==table.size()||table[cursor].id!=id)return;
  auto entry=table[cursor++];
  C3D_Tex mip{};
  if(t.width!=entry.width||t.height!=entry.height||t.fmt!=GPU_RGBA5551||
     !C3D_TexInitMipmap(&mip,t.width,t.height,GPU_RGBA4)){
   file.seekg(entry.bytes,ios::cur);
   return;
  }
  auto* p=(u16*)mip.data;
  if(!file.read((char*)p+mip.size,entry.bytes)){
   C3D_TexDelete(&mip);cursor=table.size();return;
  }
  // Convert the 1-bit alpha channel to four bits so that the smaller
  // levels can represent partial coverage. Alpha at the base stays exact.
  auto* base=(const u16*)t.data;
  for(unsigned i=0;i<t.size/2;++i){
   u16 v=base[i];
   p[i]=(v&0xf000)|((v&0x0780)<<1)|((v&0x003c)<<2)|((v&1)?15:0);
  }
  mip.param=t.param;
  C3D_TexSetFilterMipmap(&mip,GPU_LINEAR);
  // Keep rail silhouettes. Stabilize the wire pattern one level earlier.
  const bool wire=id==538||id==652;
  C3D_TexSetLodBias(&mip,wire?.12f:entry.striped?-1.75f:-.25f);
  C3D_TexDelete(&t);t=mip;++used;extra+=entry.bytes;
 }
};
