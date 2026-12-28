#pragma once
#include <cstdio>
#include <cstring>
#include <atomic>
#include <string>
#include <cstdint>
#include <cerrno>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include "nfsu/career.h"
// A/B slots keep the previous record if SD removal interrupts a write.
// The file carries no career progress, ownership table or profile identity.
namespace local40 {
struct Accept {
 template<class T> bool operator()(const T&)const{return true;}
};
struct Revision {
 std::string path;
 uint32_t serial=0;
 bool valid=false;
};
// The garage and race frontend share one Quick Race selection. A profile
// switch must load its own car before this revision can be used to save.
inline Revision quickRevision;
template<class Record> bool readSlot(const std::string& path,int i,Record& value,bool& present,bool& valid){
 std::error_code ec;
 const auto file=path+(i?".b":".a");
 valid=false;
 if(!std::filesystem::exists(file,ec))return !ec;
 present=true;
 if(!std::filesystem::is_regular_file(file,ec)||ec)return false;
 const auto size=std::filesystem::file_size(file,ec);
 if(ec)return false;
 if(size!=sizeof(Record))return true;
 std::ifstream in(file,std::ios::binary);
 if(!in.read((char*)&value,sizeof value)||in.peek()!=EOF||in.bad())return false;
 valid=value.valid()&&(value.serial&1u)==unsigned(i);
 return true;
}
// Choose by serial among usable records. Check the newest first so ordinary
// car selection validates only one catalog entry. Serial wrap is legal.
// Leave revision.path empty if either slot could not be inspected.
template<class Record,class Check=Accept> bool read(const std::string& path,Record& value,Check check={},bool* present=nullptr,Revision* revision=nullptr){
 Record r[2]{};bool ok[2]{},found=false;
 if(revision)*revision={};
 if(present)*present=true;
 for(int i=0;i<2;++i)if(!readSlot(path,i,r[i],found,ok[i]))return false;
 if(present)*present=found;
 const int newest=ok[1]&&(!ok[0]||int32_t(r[1].serial-r[0].serial)>0);
 for(int i:{newest,1-newest})if(ok[i]&&check(r[i])){
  value=r[i];
  if(revision)*revision={path,value.serial,true};
  return true;
 }
 if(revision)*revision={path,0,false};
 return false;
}
template<class Record,class Check=Accept> bool write(const std::string& path,Record value,Check check={},Revision* expected=nullptr){
 Record old{};Revision disk;
 if(read(path,old,check,nullptr,&disk))value.serial=old.serial+1;
 else value.serial=0;
 if(disk.path.empty()||!value.valid())return false;
 if(expected&&(expected->path!=path||expected->valid!=disk.valid||expected->serial!=disk.serial))return false;
 auto f=std::fopen((path+((value.serial&1)?".b":".a")).c_str(),"wb");
 if(!f)return false;
 bool ok=std::fwrite(&value,1,sizeof value,f)==sizeof value;
 if(std::fclose(f)!=0||!ok)return false;
 Record written{};bool present=false,valid=false;
 if(!readSlot(path,value.serial&1u,written,present,valid)||!valid||std::memcmp(&written,&value,sizeof value))return false;
 if(expected)*expected={path,value.serial,true};
 return true;
}
struct Settings {
 uint32_t tag=0x30534755,serial=0,bits=0;
 bool valid()const{return tag==0x30534755&&bits<64;}
};
struct Body41 {
 uint32_t tag=0x314d4755,serial=0,body=0;
 bool valid()const{return tag==0x314d4755&&body<=65535&&nfsu::valid_m3_body(nfsu::M3Body(body));}
};
inline bool saveBody41(const std::filesystem::path& path,nfsu::M3Body body){
 Body41 record;record.body=body;return write(path.string(),record,Accept{},&quickRevision);
}
struct Parts {
 uint32_t tag=0x30524755,serial=0;
 std::array<uint32_t,120> slots{};
 std::array<unsigned,9> levels{};
 unsigned unique=0;
 int turbo=-1;
 bool valid()const{return tag==0x30524755&&unique<512&&turbo>=-1&&turbo<=4&&
  std::all_of(levels.begin(),levels.end(),[](unsigned x){return x<=3;});}
};
inline void unpack(const Parts& p,nfsu::CareerRide& ride){
 ride.installed=p.slots;ride.performance=p.levels;ride.turbo_brand=p.turbo;
 for(unsigned i=0;i<9;i++)ride.unique[i]=bool(p.unique&(1u<<i));
}
inline bool saveRide(const std::filesystem::path& path,const nfsu::CareerCatalog& catalog,const nfsu::CareerProfile& profile){
 const auto& ride=profile.ride;
 Parts p;p.slots=ride.installed;p.levels=ride.performance;p.turbo=ride.turbo_brand;
 for(unsigned i=0;i<9;i++)if(ride.unique[i])p.unique|=1u<<i;
 // A rejected newer file is the slot to repair. Keep the good one intact.
 std::string error;
 if(!catalog.valid(profile,error))return false;
 auto prior=profile;
 return write(path.string(),p,[&](const Parts& old){
  unpack(old,prior.ride);return catalog.valid(prior,error);
 },&quickRevision);
}
inline bool loadRide(const std::filesystem::path& path,const nfsu::CareerCatalog& catalog,nfsu::CareerProfile& profile){
 Parts p;bool present=false;
 auto next=profile;std::string error;
 if(!read(path.string(),p,[&](const Parts& slot){
  unpack(slot,next.ride);return catalog.valid(next,error);
 },&present,&quickRevision))return !present;
 profile=std::move(next);return true;
}
}
struct RideOptions33 {
 bool manual=false,metric=true,hud=true,wet=true,cube=false,log=false;
 // The game is the sole writer during a session. A failed write stays dirty.
 unsigned savedBits=~0u;
 local40::Revision revision;
 unsigned bits()const{return manual|(metric<<1)|(hud<<2)|(wet<<3)|(cube<<4)|(log<<5);}
#ifdef HUB_TEST40
 static constexpr auto file="sdmc:/3ds/UG28Flow/cancel44";
#elif defined(SCRIPT)
 static constexpr auto file="sdmc:/3ds/UG28Flow/options40";
#else
 static constexpr auto file="sdmc:/3ds/ug-options40";
#endif
 void load(){
#if defined(SCRIPT) && !defined(LIVE_HID) && !defined(HUB_TEST40)
  return;
#endif
  local40::Settings s;
  savedBits=~0u;
  if(!local40::read(file,s,local40::Accept{},nullptr,&revision))return;
  savedBits=s.bits;
  manual=s.bits&1;metric=s.bits&2;hud=s.bits&4;wet=s.bits&8;cube=s.bits&16;log=s.bits&32;
 }
 bool save(){
#if defined(SCRIPT) && !defined(LIVE_HID) && !defined(HUB_TEST40)
  return true;
#endif
  if(savedBits==bits())return true;
  local40::Settings s;s.bits=bits();
  if(!local40::write(file,s,local40::Accept{},&revision))return false;
  savedBits=s.bits;return true;
 }
};
inline RideOptions33 options33;
struct Playlist40 {
 int menu=19,race=0;
 void choose(std::atomic<int>& slot,bool driving,bool advance=false){
  int last=slot.load();
  if(last>=0&&last<19)race=(last+int(advance))%19;
  else if(last>=19&&last<26)menu=last;
  slot=driving?race:menu;
 }
};
inline Playlist40 playlist40;
