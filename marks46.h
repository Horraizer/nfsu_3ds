#pragma once
#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
namespace marks46 {
using Word=std::uint32_t;
// Worst case from badges46.py: 26 logos and one complete brake set.
// Retain the original 1200-vertex allocation. Indices need 400 more bytes.
struct Capacity {
 static constexpr unsigned addV=3300,addI=7200;
 static constexpr unsigned markCapacity=900,brakeV=300,brakeI=500,logoN=26;
 static constexpr unsigned logoV=markCapacity+brakeV,logoI=markCapacity+brakeI;
};
struct Logo {Word key,rect,wide;};
struct Panel {Word slot,layout,count,offset;};
struct Car {const char* name;Word id,size,brakes[3];Panel panels[32];};
#include "marks46.inc"

inline const Car* car(const std::string& name){
 for(const auto& item:cars)if(name==item.name)return &item;
 return nullptr;
}
inline const Logo* logo(Word key){
 auto item=std::lower_bound(std::begin(logos),std::end(logos),key,[](const Logo& l,Word k){return l.key<k;});
 return item!=std::end(logos)&&item->key==key?item:nullptr;
}
inline bool fits(const Car& model,Word slot,Word layout){
 for(const auto& p:model.panels)if(p.slot==slot&&p.layout==layout)return true;
 return false;
}
// A change from a denser layout preserves the old unused slots in the
// profile. Suppress those draws until the original layout is selected.
inline bool dormant(const Car& model,Word slot,Word layout){
 if((slot<63||slot>66)&&slot!=100&&slot!=108)return false;
 return fits(model,slot<67?59:slot-1,layout)&&!fits(model,slot,layout);
}
inline bool supported(const std::string& name,Word slot,Word layout,Word key,bool retained){
 const auto* model=car(name);
 return model&&logo(key)&&(fits(*model,slot,layout)||(retained&&dormant(*model,slot,layout)));
}

#ifdef SHARED41
inline constexpr const char* root="reward:/marks/";
#elif defined(MARKS46_HOST_TEST)
inline constexpr const char* root="extras46/marks/";
#else
inline constexpr const char* root="romfs:/marks/";
#endif
inline bool open(std::ifstream& f,const Car* car){
 if(f.is_open())return f.good();
 f.open(std::string(root)+(car?car->name:"images")+".bin",std::ios::binary|std::ios::ate);
 Word header[3];
 const auto size=car?car->size:imageBytes;
 if(!f||f.tellg()!=std::streamoff(size)||!f.seekg(0)||!f.read(reinterpret_cast<char*>(header),12))return false;
 return car?(header[0]==0x364b524d&&header[1]==car->id&&header[2]==size):
            (header[0]==0x36474d49&&header[1]==size&&header[2]==std::size(logos));
}
}
