// Conservative sides of the PICA clip volume, in packed position units.
// Extra padding covers float24 uniform/vertex arithmetic at city coordinates.
// Never reject by detail level, projected area or distance.
struct CityClip {
 struct Bounds {s16 lo[3],hi[3];};
 struct Entry {Bounds whole;unsigned first;};
 struct Plane {
  float x,y,z,w;
  unsigned a,b,c;
  void set(const C3D_FVec& v,const C3D_FVec& h,float sign){
   x=v.x+sign*h.x;y=v.y+sign*h.y;z=v.z+sign*h.z;
   w=(v.w+sign*h.w+1.5f)*square::unit;
   a=x<0;b=y<0;c=z<0;
  }
  float outer(const Bounds& r)const{
   return w+x*(a?r.lo[0]:r.hi[0])+y*(b?r.lo[1]:r.hi[1])+z*(c?r.lo[2]:r.hi[2]);
  }
  float inner(const Bounds& r)const{
   return w+x*(a?r.hi[0]:r.lo[0])+y*(b?r.hi[1]:r.lo[1])+z*(c?r.hi[2]:r.lo[2]);
  }
 } planes[5];
 static constexpr float cameraFar=1536.f;
 static constexpr unsigned step=24;
 unique_ptr<Entry[]> groups;
 unique_ptr<Bounds[]> blocks;
 void release(){groups.reset();blocks.reset();}
 void init([[maybe_unused]] unsigned vertices){
  release();
#ifndef BASELINE
  unsigned total=0;
  for(auto* list:{&batches,&paving.tiles})for(const auto& b:*list){
   if(b.n%3||b.n/step>200000)return;
   if(b.n>step)total+=(b.n+step-1)/step;
   if(total>200000)return;
  }
  const unsigned entries=batches.size()+paving.tiles.size();
  groups.reset(new(nothrow) Entry[entries]);
  blocks.reset(new(nothrow) Bounds[total+1]);
  if(!groups||!blocks){release();return;}
  unsigned slot=0,at=0;
  for(auto* list:{&batches,&paving.tiles}){
   auto data=list==&batches?idx:paving.order.data();
   for(const auto& b:*list){
    auto& g=groups[slot++];g.first=at;
    const Bounds empty={{32767,32767,32767},{-32768,-32768,-32768}};
    g.whole=empty;
    for(unsigned k=0;k<b.n;k+=step){
     Bounds box=empty;
     for(unsigned j=k;j<min<unsigned>(k+step,b.n);++j){
      unsigned pos=b.bank+data[b.first+j];
      if(pos>=vertices){release();return;}
      s16 v[4];memcpy(v,verts+16*pos,8);
      if(v[3]!=1){release();return;}
      for(unsigned l=0;l<3;l++){
       box.lo[l]=min(box.lo[l],v[l]);box.hi[l]=max(box.hi[l],v[l]);
      }
     }
     if(b.n>step)blocks[at++]=box;
     for(unsigned l=0;l<3;l++){
      g.whole.lo[l]=min(g.whole.lo[l],box.lo[l]);
      g.whole.hi[l]=max(g.whole.hi[l],box.hi[l]);
     }
    }
   }
  }
  careerTrace("city clip entries=%u blocks=%u bytes=%u",slot,at,unsigned(entries*sizeof(Entry)+at*sizeof(Bounds)));
#endif
 }
 // Far projection has clip W = forward camera distance. Leave a
 // conservative margin for FP24 at the largest packed city offsets.
 void begin(const C3D_Mtx& m){
  const auto& v=m.r[3];
  auto& farPlane=planes[4];
  farPlane.x=-v.x;farPlane.y=-v.y;farPlane.z=-v.z;
  farPlane.w=(cameraFar+12.f-v.w)*square::unit;
  farPlane.a=v.x>0;farPlane.b=v.y>0;farPlane.c=v.z>0;
  for(unsigned j=0;j<4;j++)planes[j].set(m.r[3],m.r[j/2],j%2?1.f:-1.f);
 }
 // Keep a bit per intersecting side. Reject a whole batch only on
 // strict separation. A partially indexed span has no sub-block map.
 int side(unsigned id,unsigned count) const{
  if(!groups)return -1;
  const auto& r=groups[id].whole;
  int mask=0;
  for(int j=0;j<5;j++){
   if(planes[j].outer(r)<0)return -2;
   if(count>step&&planes[j].inner(r)<0)mask|=1<<j;
  }
  return mask?mask:-1;
 }
 bool reject(const Bounds& r,unsigned mask)const{
  do{
   if(planes[__builtin_ctz(mask)].outer(r)<0.f)return true;
   mask&=mask-1;
  }while(mask);
  return false;
 }
 // Keep the original memory budget, even on the largest tracks.
 struct Reject {
  const CityClip* city;
  const Bounds* box;
  unsigned mask;
  bool operator()()const{return city->reject(*box,mask);}
  void operator++(){++box;}
 };
 unsigned masked(u16* dst,const u16* src,unsigned n,const u8* mask,unsigned id,int test)const{
  static_assert(step==24);
  if(test<0)return copyVisible(dst,src,n,mask);
  return copyFiltered(dst,src,n,mask,Reject{this,blocks.get()+groups[id].first,unsigned(test)});
 }
 unsigned copy(u16* target,const u16* src,unsigned n,unsigned id,int test) const{
  if(test<0){memcpy(target,src,n*2);return n;}
  auto box=blocks.get()+groups[id].first;
  unsigned out=0,run=0;
  for(unsigned j=0;j<n;j+=step,++box){
   if(!reject(*box,test))continue;
   if(j>run){memcpy(target+out,src+run,(j-run)*2);out+=j-run;}
   run=j+step;
  }
  if(n>run){memcpy(target+out,src+run,(n-run)*2);out+=n-run;}
  return out;
 }
};
static CityClip cityClip;
