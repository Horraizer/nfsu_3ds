// The SD pack is immutable. Upgrade only the selected, final texture objects,
// after paving has installed its high-resolution surfaces.
static bool addDetail(){
 struct Record {u32 id,w,h,bytes,kind;};
 ifstream f("romfs:/detail.bin",ios::binary);
 u32 h[4];
 if(!f.read((char*)h,sizeof h)||h[0]!=0x354c5444||h[1]!=tex.size()||
    h[2]>tex.size()||!h[2]||h[3]>672*1024)return false;
 vector<Record> records(h[2]);
 if(!f.read((char*)records.data(),records.size()*sizeof(Record)))return false;
 unsigned used=0,total=0,last=0;
 for(auto& r:records){
  if(!r.bytes||r.bytes>h[3]-total||r.id>=tex.size()||r.kind>3||r.id+1<=last)return false;
  last=r.id+1;total+=r.bytes;
  auto& t=tex[r.id];
  // A failed high-res paving allocation may have kept the SD version.
  if(r.kind==3&&(r.w!=t.width||r.h!=t.height)){f.seekg(r.bytes,ios::cur);continue;}
  if(r.w!=t.width||r.h!=t.height||min(r.w,r.h)<16||t.maxLevel||
     t.fmt!=(r.kind==2?GPU_RGBA4:GPU_RGBA5551)||
     C3D_TexCalcTotalSize(t.size,C3D_TexCalcMaxLevel(r.w,r.h))!=t.size+r.bytes)return false;
  C3D_Tex mip{};
  if(!C3D_TexInitMipmap(&mip,r.w,r.h,GPU_TEXCOLOR(t.fmt))){f.seekg(r.bytes,ios::cur);continue;}
  if(!f.read((char*)mip.data+t.size,r.bytes)){C3D_TexDelete(&mip);return false;}
  memcpy(mip.data,t.data,t.size);
  mip.param=t.param;
  const float bias[]={-.67f,-.65f,-.5f,-1.75f};
  C3D_TexSetFilterMipmap(&mip,GPU_LINEAR);
  C3D_TexSetLodBias(&mip,bias[r.kind]);
  C3D_TexDelete(&t);t=mip;++used;
 }
 careerTrace("detail maps=%u expected=%u",used,unsigned(h[2]));
 return total==h[3]&&bool(f);
}
// A complete chain has two crossing ribbons of eight curved links.
// Join adjacent pairs along each ribbon. Keep both ends and the sag.
// Subsets from the visibility baker retain their original indices.
static inline void chainLod(u16* dest,const u16* src){
 for(unsigned i=0;i<96;i+=12,src+=12,dest+=6){
  dest[0]=src[0];dest[1]=src[7];dest[2]=src[8];
  dest[3]=src[9];dest[4]=src[4];dest[5]=src[5];
 }
}
