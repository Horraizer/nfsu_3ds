// The pack describes final textures, after any high resolution road replacement.
// The 31 road archive and all visibility and index streams stay untouched.
static bool detail40(){
 struct Item{u32 index,w,h,bytes,kind;};
 ifstream f("romfs:/detail40/"+to_string(roadKey==3?30:roadKey)+".bin",ios::binary);
 u32 h[4];
 if(!f.read((char*)h,sizeof h)||h[0]!=0x3044504d||h[1]!=tex.size()||!h[2]||
    h[2]>tex.size()||!h[3]||h[3]>448*1024)return false;
 vector<Item> items(h[2]);vector<u8> seen(tex.size());
 if(!f.read((char*)items.data(),sizeof(Item)*items.size()))return false;
 unsigned total=0,used=0,leaves=0;
 for(auto r:items){
  if(!r.bytes||r.bytes>h[3]-total||r.index>=tex.size()||seen[r.index]++||
     r.kind>2||min(r.w,r.h)<16||max(r.w,r.h)>256||(r.w&(r.w-1))||(r.h&(r.h-1)))return false;
  total+=r.bytes;
  auto& t=tex[r.index];
  if(r.kind==2&&(t.width!=r.w||t.height!=r.h)){f.seekg(r.bytes,ios::cur);continue;}
  if(t.width!=r.w||t.height!=r.h||t.maxLevel||t.fmt!=GPU_RGBA5551||
   C3D_TexCalcTotalSize(t.size,C3D_TexCalcMaxLevel(r.w,r.h))!=t.size+r.bytes)return false;
  C3D_Tex mip{};
  if(linearSpaceFree()<t.size+r.bytes+2048*1024||
     !C3D_TexInitMipmap(&mip,r.w,r.h,r.kind==1?GPU_RGBA4:GPU_RGBA5551)){
   f.seekg(r.bytes,ios::cur);continue;
  }
  if(!f.read((char*)mip.data+t.size,r.bytes)){C3D_TexDelete(&mip);return false;}
  if(r.kind==1){
   auto* dst=(u16*)mip.data;auto* src=(const u16*)t.data;
   for(unsigned i=0;i<t.size/2;++i){
    unsigned v=src[i];
    dst[i]=(v&0xf000)|((v&0x780)<<1)|((v&0x3c)<<2)|((v&1)?15:0);
   }
   ++leaves;
  }else memcpy(mip.data,t.data,t.size);
  mip.param=t.param;
  C3D_TexSetFilterMipmap(&mip,GPU_LINEAR);
  C3D_TexSetLodBias(&mip,r.kind==2?-1.75f:r.kind==1?-.35f:-.67f);
  C3D_TexDelete(&t);t=mip;++used;
 }
 careerTrace("detail40 road=%u maps=%u expected=%u cutouts=%u",roadKey,used,h[2],leaves);
 return total==h[3]&&bool(f);
}
