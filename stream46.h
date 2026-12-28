#pragma once
// The permanent city has no groups for these collision proxies. Read the
// exact same authored placements from another road of the installed pack.
// No loads after grid setup. The buffer is immutable until the grid fence.
struct StreamGroup46 {
 u16 road,section,instance,source;
 u32 model,indexOffset,vertexOffset;
 u16 n,vertices,span,texture;
 int dx,dy;
 u32 checksum;
};
struct StreamArea46 {u16 road,section,start,count;};
#include "stream46.inc"

struct StreamProps46 {
 static constexpr u32 bank=~2u,extraSlot=1023;
 struct Vertex {int16_t x,y,z,w,u,v;u32 color;};
 static_assert(sizeof(Vertex)==16);
 struct Entry {
  PropScene46::Body body{};
  const StreamGroup46* row=nullptr;
  bool moving=false;
  float x=0,y=0,z=0,r=0;
 };
 vector<Entry> actors;
 vector<Batch> batches;
 Vertex* vertices=nullptr;
 u16* indices=nullptr;
 C3D_Tex extra{};
 unsigned live=0;
 bool memoryMiss=false;
 void release(){
  if(vertices)linearFree(vertices);
  if(extra.data)C3D_TexDelete(&extra);
  extra={};vertices=nullptr;indices=nullptr;live=0;memoryMiss=false;
  vector<Entry>().swap(actors);vector<Batch>().swap(batches);
 }
 static u32 hash(const void* data,unsigned n,u32 h=2166136261u){
  const auto* p=static_cast<const u8*>(data);
  for(unsigned j=0;j<n;++j)h=(h^p[j])*16777619u;
  return h;
 }
 // Read whole indexed groups. Only compact duplicate vertices of a single
 // batch. Preserve the original indices' order, UV, tint and material.
 template<class Read> bool load(unsigned road,unsigned textures,Read read){
  release();
  unsigned nv=0,ni=0;
  for(const auto& row:streamGroups46)if(row.road==road){nv+=row.vertices;ni+=row.n;}
  if(!nv)return true;
  if(nv>=65535||square::unit!=16)return false;
  const unsigned bytes=nv*sizeof(Vertex)+ni*sizeof(u16);
  vertices=static_cast<Vertex*>(linearAlloc(bytes));
  if(!vertices){memoryMiss=true;return false;}
  indices=reinterpret_cast<u16*>(vertices+nv);
  // ug28 caches just two decoded pages. Read increasing index offsets
  // per file, then increasing vertex offsets, retaining original draw order.
  struct Part {const StreamGroup46* row;unsigned first,base;};
  vector<Part> parts;
  vector<Vertex> scratch;
  vector<u16> remap;
  unsigned v=0,i=0;
  bool needExtra=false;
  for(const auto& row:streamGroups46)if(row.road==road){
   if(row.texture==extraSlot&&road==2)needExtra=true;
   else if(row.texture>=textures)return false;
   if(actors.empty()||actors.back().row->section!=row.section||
      actors.back().row->instance!=row.instance){
    auto& entry=actors.emplace_back();
    entry.row=&row;entry.body.first=batches.size();entry.body.actor=~0u;
   }
   ++actors.back().body.count;
   batches.push_back({i,row.n,row.texture,bank,0,0,0,0});
   parts.push_back({&row,i,v});
   i+=row.n;v+=row.vertices;
  }
  if(v!=nv||i!=ni)return false;
  sort(parts.begin(),parts.end(),[](const Part& a,const Part& b){
   if(a.row->source!=b.row->source)return a.row->source<b.row->source;
   return a.row->indexOffset<b.row->indexOffset;
  });
  for(const auto& part:parts){
   const auto& row=*part.row;
   if(!read(row.source,row.indexOffset,indices+part.first,row.n*sizeof(u16)))return false;
  }
  sort(parts.begin(),parts.end(),[](const Part& a,const Part& b){
   if(a.row->source!=b.row->source)return a.row->source>b.row->source;
   if(a.row->vertexOffset!=b.row->vertexOffset)return a.row->vertexOffset<b.row->vertexOffset;
   return a.first<b.first;
  });
  for(const auto& part:parts){
   const auto& row=*part.row;
   i=part.first;
   scratch.resize(row.span);
   unsigned n=row.n*sizeof(u16),m=row.span*sizeof(Vertex);
   if(!read(row.source,row.vertexOffset,scratch.data(),m)||
      hash(scratch.data(),m,hash(indices+i,n))!=row.checksum)return false;
   const unsigned low=*min_element(indices+i,indices+i+row.n);
   remap.assign(row.span,65535);
   unsigned at=part.base;
   const unsigned end=at+row.vertices;
   for(unsigned j=i;j<i+row.n;++j){
    unsigned id=indices[j]-low;
    if(id>=row.span)return false;
    auto& mapped=remap[id];
    if(mapped==65535){
     if(at>=end)return false;
     auto p=scratch[id];
     const int x=p.x+row.dx,y=p.y+row.dy;
     if(x<-32768||x>32767||y<-32768||y>32767)return false;
     p.x=int16_t(x);p.y=int16_t(y);
     vertices[at]=p;mapped=u16(at++);
    }
    indices[j]=mapped;
   }
   if(at!=end)return false;
  }
  GSPGPU_FlushDataCache(vertices,bytes);
  // Only road 2 lacks one of the source images. It uses the same native
  // texture format as the loaded city, with no extra slot in its table.
  if(needExtra){
   if(textures>extraSlot)return false;
   if(!C3D_TexInit(&extra,64,64,GPU_RGBA5551)){memoryMiss=true;return false;}
   if(!read(12,streamTextureOffset46,extra.data,8192)||
      hash(extra.data,8192)!=streamTextureHash46)return false;
   C3D_TexSetFilter(&extra,GPU_LINEAR,GPU_LINEAR);
   C3D_TexSetWrap(&extra,GPU_REPEAT,GPU_REPEAT);C3D_TexFlush(&extra);
  }
  return true;
 }
 static bool same(const StreamGroup46& row,const nfsu::RaceProp& p){
  return p.section==row.section&&p.instance==row.instance&&p.model==row.model;
 }
 void bind(const nfsu::RaceSession& s){
  if(!s.props())return;
  const auto& props=s.props()->objects();
  for(auto& a:actors){
   auto& b=a.body;
   for(unsigned j=0;j<props.size();++j)if(same(*a.row,props[j])){
    b.actor=j;b.origin=PropScene46::origin(props[j]);b.axes=props[j].state.rigid_body.axes;
    a.x=b.origin[0];a.y=b.origin[1];a.z=b.origin[2];
    float radius=0;
    for(unsigned d=b.first;d<b.first+b.count;++d){
     const auto& g=batches[d];
     for(unsigned k=g.first;k<g.first+g.n;++k){
      const auto& pt=vertices[indices[k]];
      float dx=pt.x/16.f-a.x,dy=pt.y/16.f-a.y,dz=pt.z/16.f-a.z;
      radius=max(radius,dx*dx+dy*dy+dz*dz);
     }
    }
    a.r=sqrtf(radius);break;
   }
  }
 }
 // Camera polygons from TRACKB 34151 and section lists from 34152.
 // The station selector still applies to every permanent city group.
 static bool resident(const StreamGroup46& row,float x,float y){
  for(const auto& z:streamAreas46)if(z.road==row.road&&z.section==row.section){
   bool inside=false;
   for(unsigned j=0,k=z.count-1;j<z.count;k=j++){
    const auto& a=streamPoints46[z.start+j];
    const auto& b=streamPoints46[z.start+k];
    if((a[1]>y)!=(b[1]>y)&&x<(b[0]-a[0])*(y-a[1])/(b[1]-a[1])+a[0])inside=!inside;
   }
   if(inside)return true;
  }
  return false;
 }
 void capture(const nfsu::RaceSession& s,const C3D_Mtx& world,float eyeX,float eyeY){
  live=0;
  if(actors.empty()||!s.props())return;
  const auto& props=s.props()->objects();
  RoadFrustum planes(world);
  unsigned section=~0u;
  bool active=false;
  for(auto& a:actors){
   auto& b=a.body;b.live=false;
   if(b.actor>=props.size())continue;
   const auto& p=props[b.actor];
   if(!same(*a.row,p)||p.expired)continue;
   if(section!=p.section){
    active=resident(*a.row,eyeX,eyeY);section=p.section;
   }
   if(!p.moved&&(!active||planes.outside(a.x,a.y,a.z,a.r)))continue;
   b.live=true;a.moving=p.moved;++live;
   if(p.moved)PropScene46::move(b,p);
  }
 }
 template<class Submit> void draw(const C3D_Mtx& world,const C3D_Mtx& packed,Submit submit)const{
  bool fixed=false;
  for(const auto& a:actors){
   const auto& b=a.body;
   if(!b.live)continue;
   if(a.moving){
    C3D_Mtx m;Mtx_Multiply(&m,&world,&b.pose);bindStatic(m);fixed=false;
   }else if(!fixed){bindStatic(packed);fixed=true;}
   for(unsigned j=b.first;j<b.first+b.count;++j)submit(batches[j],indices);
  }
 }
};
static StreamProps46 streamProps;
