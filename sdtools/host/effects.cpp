#include "nfsu/turbo_audio.h"
#include "nfsu/collision_audio.h"
#include "nfsu/intro_grid.h"
#include <iostream>
#include "nfsu/race_hud.h"
#include "nfsu/frontend.h"
#include "nfsu/frontend_scene.h"
#include "nfsu/audio.h"
#include "nfsu/engine_audio.h"
#include "nfsu/race_gpu_scene.h"
#include <fstream>
#include "nfsu/car_assets.h"
#include <cstdio>
#include <stdexcept>
using namespace nfsu;
namespace fs=std::filesystem;
template<class T>void put(FILE* f,const T& item){if(fwrite(&item,sizeof item,1,f)!=1)throw std::runtime_error("file");}
int main(int argc,char**argv)try{
 if(argc!=2)return 2;
 fs::path root=argv[1];std::string err;
 auto ok=[&](bool v){if(!v)throw std::runtime_error(err);};
 IntroGrid grid;ok(load_intro_grid(root,grid,err));
 auto& player=grid.actors.at(1);auto& perf=*player.config.performance;
 printf("induction %d nitrous %d\n",perf.induction,perf.nitrous);
 auto get=[&](fs::path path){
   std::ifstream source(root/path,std::ios::binary);
   if(!source)throw std::runtime_error("missing bank "+path.string());
   return std::vector<uint8_t>(std::istreambuf_iterator<char>(source),{});
 };
 auto hit=get("Sound/IG_GLOBAL/IMPACT_MB.abk");
 auto scrape=get("Sound/IG_GLOBAL/SCRAPE_MB.abk");
 auto curves=audio::collision_graph(hit,scrape);
 auto turbine=get(audio::turbo_sound_bank(perf.induction));
 auto nos=get(std::string("Sound/NOS/Nitrous_0")+(perf.nitrous>=2?"1":"0")+"_MB.abk");
 std::array<uint8_t,100> record{};
 std::ifstream db(root/"Global/GLOBALB.BUN",std::ios::binary);
 db.seekg(player.assets.record_offset+0x9c0+perf.induction*100);
 if(!db.read((char*)record.data(),record.size()))return 7;
 auto tuning=audio::turbo_sound_tuning(record.data(),record.size());
 FILE* f=fopen("romfs/racefx.bin","wb");if(!f)return 3;
 put(f,0x3158465au);put(f,tuning);put(f,curves);
 // Append the six banks introduced after the first version of the exporter.
 auto skid=get("Sound/SKIDS/SKID_PAV_MB.abk");
 auto shift0=get("Sound/CAR_2/ENG_UG_0/SHIFTING_SML_MB.abk");
 auto shift1=get("Sound/CAR_2/ENG_UG_1/SHIFTING_MED_MB.abk");
 auto shift2=get("Sound/CAR_2/ENG_UG_2/SHIFTING_MED_MB.abk");
 auto shift3=get("Sound/CAR_2/ENG_UG_3/SHIFTING_LRG_MB.abk");
 for(auto bank:{&turbine,&nos,&hit,&scrape,&skid,&shift0,&shift1,&shift2,&shift3}){
  auto parsed=audio::parse_abk(*bank);
  printf("%zu bytes %zu samples\n",bank->size(),parsed.samples.size());
  for(auto& s:parsed.samples)if(s.index<5||s.index==30||s.index==42)
    printf(" %u %uHz x%u frames %u loop %u to %u\n",s.index,s.rate,s.channels,s.frames,s.loop_start,s.loop_end);
  put(f,unsigned(bank->size()));if(fwrite(bank->data(),1,bank->size(),f)!=bank->size())return 4;
 }
 if(fclose(f))return 5;
 // The prologue uses the tuned Integra. Keep the same parameter record
 // and bank order as the regular garage exports.
 CarAssets car;
 ok(load_car_assets(root/"Global/GLOBALB.BUN","INTEGRA",car,err));
 auto model=audio::engine_audio_selection("INTEGRA",1);
 db.seekg(car.record_offset+0x9c0+100);
 if(!db.read((char*)record.data(),record.size()))return 6;
 f=fopen("romfs/engine.dat","wb");if(!f)return 7;
 put(f,unsigned(model.group));put(f,1u);put(f,record);
 for(auto name:{model.engine,model.exhaust}){
  auto bank=get(name);
  put(f,unsigned(bank.size()));
  if(fwrite(bank.data(),1,bank.size(),f)!=bank.size())return 8;
 }
 return fclose(f);
}catch(std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}
