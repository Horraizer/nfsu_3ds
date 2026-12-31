#pragma once
#include "nfsu/traffic_model.h"
#include "nfsu/race_random.h"
#include "nfsu/start_crowd.h"
namespace square {
// Persistent settings stream. Keep the preloaded meshes in their original
// order. A traffic actor references the appropriate mesh without taking ownership.
struct GridStream {
 std::uint32_t next=0x12345678u,soundSeed=0x12345678u;
 unsigned series=0;
 std::vector<int> retained;
 std::array<nfsu::TrafficModelRecord,35> table{};
 bool ready=false;
 void leave(){series=0;retained.clear();}
 bool prepare(const std::filesystem::path& global){
  if(ready)return true;
  auto types=nfsu::load_car_type_table(global);
  if(!types.ok()||types.records.size()!=table.size())return false;
  std::ifstream file(global,std::ios::binary);
  std::array<unsigned char,0xc90> record;
  for(auto& t:types.records){
   if(t.index>=table.size()||!file.seekg(t.offset)||
      !file.read(reinterpret_cast<char*>(record.data()),record.size())||
      !nfsu::decode_traffic_model_record(record.data(),record.size(),table[t.index])||
      table[t.index].id!=int(t.index))return false;
  }
  ready=true;return true;
 }
 // A continuing tournament keeps its first traffic slots. Starting a
 // later round without that live roster uses this track's own population.
 // The packed mesh bank is shared by both cases and remains immutable.
 static int requested(unsigned track,unsigned direction,unsigned selector){
  struct Pool{unsigned track;int count[8];};
  static constexpr Pool pools[]={
#include "pool33.inc"
  };
  if(direction>1||selector>3)return -1;
  for(auto& p:pools)if(p.track==track)return p.count[2*selector+direction];
  return -1;
 }
 bool stage(unsigned event,unsigned track,bool tournament,unsigned direction,unsigned selector,
            const std::vector<nfsu::RaceTrafficSetup>& bank,
            std::vector<nfsu::RaceTrafficSetup>& roster,
            std::array<unsigned,nfsu::kRaceTrafficCapacity>& mesh,
            std::uint32_t& seed,std::string& error){
  const bool same=tournament&&series==event&&event;
  const int count=same?int(retained.size()):tournament?requested(track,direction,selector):int(bank.size());
  if(count<0||unsigned(count)>mesh.size()||bank.size()>mesh.size()){
   error="traffic roster size";return false;
  }
  std::uint32_t rng=same?next:nfsu::authored_race_roster_seed(next);
  std::vector<int> used;used.reserve(count);
  for(unsigned i=0;i<unsigned(count);++i){
   int id=same?retained[i]:nfsu::choose_traffic_model(table.data(),table.size(),track,used.data(),i,rng).id;
   auto at=std::find_if(bank.begin(),bank.end(),[&](const auto& r){return int(r.car_type)==id;});
   if(at==bank.end()){error="missing traffic model "+std::to_string(id);return false;}
   used.push_back(id);mesh[i]=unsigned(at-bank.begin());
  }
  roster.resize(count);
  for(unsigned i=0;i<unsigned(count);++i)roster[i]=bank[mesh[i]];
  auto draw=nfsu::race_startup_random(rng,track);
  seed=draw.before_world%0x7fffffffU;next=draw.next_global;
  soundSeed=draw.sound_seed;
  if(tournament){series=event;retained=std::move(used);}else leave();
  return true;
 }
 // A drag with traffic consumes the road playlist but never loads a crowd.
 // The timing triple is stored at the start of every packed scene record.
 bool dragClock(const std::filesystem::path& root,unsigned cars,unsigned slot,
                std::uint32_t& state,float& count,unsigned& tail){
  using U=std::uint32_t;
  struct Entry {U track,id,offset;};
  struct Header {U tag,sizes[10],list[10][64],n;Entry keys[768];};
  auto h=std::make_unique<Header>();
  std::ifstream f(root/"opening.bin",std::ios::binary);
  if(!f.read(reinterpret_cast<char*>(h.get()),sizeof(Header))||h->tag!=0x1233464f||h->n>768)return false;
  const unsigned play=nfsu::road_start_playlist(cars,slot);
  if(play>=10||!h->sizes[play]||h->sizes[play]>64)return false;
  auto scene=h->list[play][nfsu::race_random_index(state,h->sizes[play])];
  for(unsigned i=0;i<h->n;++i)if(h->keys[i].id==scene){
   U times[3];
   if(!f.seekg(h->keys[i].offset)||!f.read(reinterpret_cast<char*>(times),sizeof times)||
      times[0]>10000||times[1]>10000||times[1]<=times[2])return false;
   const double frame=1./30.;
   count=float((double(times[1])*frame-double(times[2])*frame)*double(1.f/3.f));
   tail=times[0];return true;
  }
  return false;
 }
};
}