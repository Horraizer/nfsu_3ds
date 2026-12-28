// Host exporter for the shared 41 geometry. Read-only PC installation.
// Arguments: retail root, new raw directory, optional single car.
#include "nfsu/frontend_scene.h"
#include "nfsu/frontend_preset.h"
#include "nfsu/career_garage.h"
#include "nfsu/intro_grid.h"
#include "nfsu/race_gpu_scene.h"
#include "nfsu/texture.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <stdexcept>

using namespace std;
using namespace nfsu;
namespace fs=std::filesystem;
using U=uint32_t;
namespace {
void need(bool ok,const string& message){if(!ok)throw runtime_error(message);}
struct Stream {
 ofstream f;
 explicit Stream(const fs::path& path):f(path,ios::binary){f.exceptions(ios::failbit|ios::badbit);}
 void write(const void* p,size_t n){f.write(static_cast<const char*>(p),n);}
 void val(U v){write(&v,4);}
 void texture(const RenderTexture& tex){
  need(tex.usable()&&tex.storage==RenderTextureStorage::rgba8&&tex.payload().size()==4*tex.width*tex.height,"bad image");
  val(tex.width);val(tex.height);val(tex.alpha_test_mode);val(tex.alpha_blend_mode);
  write(tex.payload().data(),tex.payload().size());
 }
};
template<class Instance,class Draw>
void points(Stream& out,const StockFrame& car,const Instance& inst,const Draw& d){
 const auto& mesh=car.scene.meshes.at(inst.mesh);
 const auto& m=inst.transform;
 out.val(d.index_count);
 for(unsigned i=d.first_index;i<d.first_index+d.index_count;++i){
  const auto& tri=mesh.triangles.at(i/3);
  const auto& p=mesh.vertices.at(i%3==0?tri.a:i%3==1?tri.b:tri.c);
  auto x=[&](int j){return p.px*m[j]+p.pz*m[4+j]+p.py*m[8+j]+m[12+j];};
  auto n=[&](int j){return p.nx*m[j]+p.nz*m[4+j]+p.ny*m[8+j];};
  float v[]={-x(1),x(0),x(2),p.u,p.v,-n(1),n(0),n(2)};
  out.write(v,sizeof v);
 }
}
using SponsorMap=map<U,pair<U,U>>;
SponsorMap resolve(const StockFrame& car,const InstalledPartSelection& installed,const vector<pair<U,U>>& brands){
 SponsorMap ids;
 string error;
 // Use the original shape/name lookup for the actual hood and glass.
 for(auto [key,index]:brands){
  auto current=installed;
  fill_n(current.records.begin()+59,56,index);
  StockParts parts;
  FrontendSponsorHashes hashes;
  need(select_installed_parts(car.parts,car.report.car_type_name,current,parts,error),error);
  need(resolve_frontend_sponsors(car.parts,parts,hashes,error),error);
  need(hashes[0][0]!=bin_hash("DEFAULTALPHA")&&hashes[1][0]!=bin_hash("DEFAULTALPHA"),"empty sponsor");
  // Collapse only after checking that every position on both layouts
  // resolves to the same RECT or WIDE texture in the native bindings.
  for(unsigned panel=0;panel<7;++panel)for(auto value:hashes[panel])
   need(value==hashes[panel==1||panel==2?1:0][0],"unexpected sponsor shape");
  ids[key]={hashes[0][0],hashes[1][0]};
 }
 return ids;
}
void sponsors(const StockFrameInputs& inputs,StockFrame& car,Stream& out,const SponsorMap& ids){
 string error;
 vector<U> wanted;
 for(auto [key,hash]:ids){wanted.push_back(hash.first);wanted.push_back(hash.second);}
 sort(wanted.begin(),wanted.end());
 wanted.erase(unique(wanted.begin(),wanted.end()),wanted.end());
 vector<RenderTextureSource> sources(1+car.shared_sets.size());
 sources[0].bytes=&inputs.files[1].bytes;sources[0].packs.push_back(&car.car_pack);sources[0].wanted=&wanted;
 const vector<const vector<unsigned char>*> bytes={&inputs.files[2].bytes,
        &inputs.files[3].bytes,&inputs.wheel_textures.bytes,&inputs.exhaust_textures.bytes};
 for(size_t n=0;n<car.shared_sets.size();++n){
  sources[n+1].bytes=bytes.at(n);sources[n+1].wanted=&wanted;
  sources[n+1].complete=car.shared_sets[n].complete;
  for(const auto& pack:car.shared_sets[n].packs)sources[n+1].packs.push_back(&pack);
 }
 RenderTextureSet textures;
 need(decode_render_texture_sources(sources,RenderTextureLimits{},textures,error),error);
 out.val(ids.size());
 for(auto [key,hash]:ids){
  out.val(key);
  for(auto id:{hash.first,hash.second}){
   auto it=find_if(textures.textures.begin(),textures.textures.end(),[&](const auto& tex){return tex.claims_hash(id);});
   need(it!=textures.textures.end(),"sponsor "+to_string(key)+" missing "+to_string(id));
   out.val(id);out.texture(*it);
  }
 }
}
void exportCar(const CareerCatalog& c,const vector<unsigned char>& bytes,const fs::path& root,
               const fs::path& out,const string& name,const vector<pair<U,U>>& brands){
 string error;
 StockFrameInputs inputs;CarAssets assets;
 need(load_car_assets(root/"Global/GLOBALB.BUN",name,assets,error),error);
 need(read_car_frame_inputs(root,assets,inputs,true,error),error);
 need(read_exhaust_family_inputs(root,inputs),"exhaust data");
 const char* panelNames[]={"HOOD_RECT","FRONT_WINDOW_WIDE","REAR_WINDOW_WIDE","LEFT_DOOR_RECT","RIGHT_DOOR_RECT","LEFT_QUARTER_RECT","RIGHT_QUARTER_RECT"};
 Stream panels(out/(name+".raw")),brakes(out/(name+".brake"));
 SponsorMap ids;
 cout<<name;
 for(unsigned tier=0;tier<4;++tier){
  CareerProfile p;p.car=name;p.ride.performance[8]=tier;
  for(unsigned j=0;j<7;++j){
   auto layout=bin_hash(name+"_DECAL_"+panelNames[j]+(tier|| (j>=1&&j<=4)?"_MEDIUM":"_SMALL"));
   if(c.tuning().find_part(name,19+j,layout))p.ride.installed[19+j]=layout;
  }
  CareerRideSetup ride;
  need(resolve_career_ride(bytes,c,p,ride,error),error);
  // A closed stock hood still needs the engine record for the native
  // panel-0 sponsor lookup. Never set preview or expose the engine.
  auto& selection=ride.request.installed_parts;
  const auto engine=find_car_part(c.tuning().parts(),bin_hash(name),12,kAnyPartName,kNoCarPart,0);
  need(engine!=kNoCarPart,"stock engine missing");
  selection.records[12]=engine;
  auto car=make_unique<StockFrame>();
  need(prepare_stock_frame(inputs,ride.request,ride.skin,*car,error,true,nullptr),error);
  need(bind_frontend_runtime_skin(*car,ride.request,error),error);
  if(tier==0){ids=resolve(*car,selection,brands);sponsors(inputs,*car,panels,ids);}
  if(tier==1)need(ids==resolve(*car,selection,brands),"alternate layout changes sponsor keys");
  unsigned hood=0,brakeCount=0;
  for(const auto& inst:car->scene.instances){
   const unsigned slot=inst.part_slot;
   if(slot!=16&&(tier>=2||slot<19||slot>25))continue;
   for(const auto& d:car->scene.draws)if(d.mesh==inst.mesh&&d.index_count){
    if(slot==16){
     if(!d.drawable)continue;
     const auto tex=inst.brake_left_texture!=kNoHandle&&d.texture_hash==kBrakeGlobalHash?
         inst.brake_left_texture:d.texture;
     need(tex<car->scene.textures.size(),"unresolved brake draw");
     brakes.val(tier);brakes.val(inst.copy);brakes.val(d.material_key_hash);
     const bool skin=d.texture_hash==bin_hash("GLOBAL_SKIN1");
     brakes.val(skin);
     if(!skin)brakes.texture(car->scene.textures.at(tex));
     points(brakes,*car,inst,d);++brakeCount;
    }else if(d.texture_hash>=0x910E6654U&&d.texture_hash<=0x910E665BU){
     need(p.ride.installed[slot]!=0,"layout absent");
     panels.val(59+(slot-19)*8+d.texture_hash-0x910E6654U);
     panels.val(p.ride.installed[slot]);points(panels,*car,inst,d);
     if(slot==19)++hood;
    }
   }
  }
  cout<<" "<<tier<<"="<<hood<<"/"<<brakeCount;
 }
 cout<<endl;
 panels.f.close();brakes.f.close();
}
}
int main(int argc,char** argv)try{
 need(argc==3||argc==4,"marks46 retail fresh-output [car]");
 const fs::path root=argv[1],out=argv[2];
 CareerCatalog catalog;string error;
 need(catalog.load(root,error),error);
 vector<unsigned char> bytes;vector<RaceTableIssue> issues;
 need(load_race_image(root/"Global/GLOBALB.BUN",bytes,issues),"globals");
 vector<pair<U,U>> brands;
 for(auto& part:catalog.tuning().parts().records)if(part.slot==58)brands.emplace_back(part.part_name_hash,part.index);
 need(brands.size()==100,"sponsor count");
 need(fs::create_directory(out),"fresh output required");
 unsigned done=0;
 for(auto& car:catalog.cars())if(argc==3||car.name==argv[3]){
  exportCar(catalog,bytes,root,out,car.name,brands);++done;
 }
 need(done==(argc==3?20:1),"incomplete car set");
 cout<<"PASS marks46 "<<done<<" cars"<<endl;
}catch(const exception& e){cerr<<"FAIL "<<e.what()<<endl;return 1;}
