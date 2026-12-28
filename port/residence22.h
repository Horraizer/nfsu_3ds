#pragma once
// Track mirrors are immutable for the entire race. Retain the CPU copy
// for road projection. An allocation miss only changes data residency.
struct CityResident22 {
 struct Map {unsigned bank;u8* base;};
 Map map[5]{};
 unsigned count=0,hits=0,bytes=0;
 bool enabled=true;
 void release(){
    for(unsigned j=0;j<count;j++)vramFree(map[j].base);
    count=bytes=0;
 }
 void load(){
    release();
    struct Rank {unsigned bank,size;uint64_t score;};
    vector<Rank> order;
    for(auto& b:batches){
      if(none_of(order.begin(),order.end(),[&](auto& k){return k.bank==b.bank;}))order.push_back({b.bank,0,0});
      if(order.size()>48)return;
    }
    sort(order.begin(),order.end(),[](auto& a,auto& b){return a.bank<b.bank;});
    for(unsigned j=0;j<order.size();++j){
      unsigned end=j+1<order.size()?order[j+1].bank:vertexBytes/16;
      order[j].size=(end-order[j].bank)*16;
    }
    // A segment must cover every reachable index, including road tiles.
    for(auto* list:{&batches,&paving.tiles}){
      auto src=list==&batches?idx:paving.order.data();
      for(auto& b:*list){
        auto it=lower_bound(order.begin(),order.end(),b.bank,[](auto& k,unsigned bank){return k.bank<bank;});
        if(it==order.end()||it->bank!=b.bank)return;
        if(b.n&&unsigned(*max_element(src+b.first,src+b.first+b.n))>=it->size/16)return;
      }
    }
    for(unsigned j=0;j<wideIds.size();++j){
      auto& b=batches[wideIds[j]];
      auto it=lower_bound(order.begin(),order.end(),b.bank,[](auto& k,unsigned bank){return k.bank<bank;});
      it->score+=uint64_t(b.n)*(1+(j<wideStart[min<size_t>(4,wideStart.size()-1)]?80:0));
    }
    sort(order.begin(),order.end(),[](auto& a,auto& b){return a.score>b.score;});
    for(auto& item:order){
      const unsigned n=(item.size+127)&~127u;
      if(count>=5||!item.score||n<128||n+bytes>2180*1024||n+1100*1024>vramSpaceFree())continue;
      auto* dst=static_cast<u8*>(vramAlloc(n));
      if(!dst)continue;
      auto* from=verts+16*item.bank;
      if(R_FAILED(GSPGPU_FlushDataCache(from,n))){vramFree(dst);continue;}
      C3D_SyncTextureCopy((u32*)from,0,(u32*)dst,0,n,8);
      map[count++]={item.bank,dst};bytes+=n;
      careerTrace("resident bank=%u bytes=%u free=%u",item.bank,n,vramSpaceFree());
    }
 }
 u8* address(unsigned bank, unsigned n){
    if(enabled)for(unsigned j=0;j<count;j++)if(map[j].bank==bank){hits+=n;return map[j].base;}
    return verts+16*bank;
 }
} resident22;
// Match complete immutable spans by address AND length. No hash-only hits.
// No in-flight allocation is rewritten. The next cache generation is
// opened only after the preceding frame fence has actually returned.
struct IndexShelf22 {
 struct Range{const u16* src;unsigned n;};
 struct Entry{unsigned first=0,length=0,n=0;Range list[12]{};};
 static constexpr unsigned size=512*1024;
 static constexpr unsigned cells=512;
 unique_ptr<Entry[]> buckets;
 u16* pool=nullptr;
 unsigned high=0,mark=0,rest=0,used=0,bytes=0,hits=0;
 Range ranges[12]{};
 bool plain=false,retire=false,active=true;
 void release(){
    if(pool)linearFree(pool);
    pool=nullptr;buckets.reset();high=mark=rest=0;retire=false;
 }
 void setup(){
    release();
    if(linearSpaceFree()<=size*2+3*1024*1024)return;
    buckets.reset(new(nothrow) Entry[cells]);
    if(buckets)pool=(u16*)linearAlloc(size*2);
 }
 void start(){
    used=hits=bytes=0;
    // On exhaustion force one complete build into the alternate stream.
    // That submission's fence protects the old pool. Until then, append
    // only and never recycle or roll back a single GPU-visible byte.
    if(retire&&rest==0)rest=1;
    if(retire&&rest==2){
       for(unsigned j=0;j<cells;j++)buckets[j].length=0;
       high=mark=rest=0;retire=false;
    }
    plain=pool&&active&&rest!=1;
 }
 void fence(){if(rest==1)rest=2;}
 bool publish(){
    if(high==mark)return true;
    if(R_FAILED(GSPGPU_FlushDataCache(pool+mark,(high-mark)*2)))return false;
    mark=high;return true;
 }
 void gather(const u16* src,unsigned n,u16* out){
    if(!n)return;
    if(plain&&used<12){ranges[used++]={src,n};return;}
    if(plain)spill(out);
    memcpy(out,src,2*n);
 }
 void spill(u16* end){
    while(used){auto& r=ranges[--used];end-=r.n;memcpy(end,r.src,r.n*2);}
    plain=false;
 }
 const u16* finish(Batch& b,u16* stream){
    auto out=stream;
    if(used&&b.n>=96){
      auto& r=ranges[0];
      auto& cell=buckets[((uintptr_t(r.src)>>3)^(uintptr_t(r.src)>>12)^b.n)&(cells-1)];
      bool same=cell.n==b.n&&cell.length==used;
      for(unsigned k=0;k<used&&same;k++)same=cell.list[k].src==ranges[k].src&&cell.list[k].n==ranges[k].n;
      if(same){
         ++hits;bytes+=2*b.n;
      }else if(high+b.n<=size){
         cell={};cell.first=high;cell.length=used;cell.n=b.n;
         for(unsigned k=0;k<used;k++){
            auto& f=ranges[k];cell.list[k]=f;
            memcpy(pool+high,f.src,f.n*2);high+=f.n;
         }
         high=(high+15)&~15u;
         same=true;
      }else retire=true;
      if(same){
        out=pool;b.first=cell.first;
#ifdef CHECK22
        unsigned pos=cell.first;
        for(unsigned j=0;j<used;j++){
          if(memcmp(out+pos,ranges[j].src,2*ranges[j].n))throw runtime_error("shelf mismatch");
          pos+=ranges[j].n;
        }
        if(pos-cell.first!=b.n)throw runtime_error("shelf length");
#endif
        used=0;
      }
    }
    if(used)spill(stream+b.first+b.n);
    plain=pool&&active&&rest!=1;
    return out;
 }
} shelf22;
