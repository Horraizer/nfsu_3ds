#include "lamp39.h"
// Retain one shared city across the starter selection. Models, physics and
// sounds are session resources. The city is the first eviction candidate.
// Every ownership transfer here runs after both workers and PICA are idle.
struct DisplayCar {
 string name;
 MeshCar body;
 vector<C3D_Tex> images;
 nfsu::VehicleSpec spec{};
 void exchange(){
  swap(models[0],body);paint.swap(images);swap(engine.spec,spec);
 }
};
static DisplayCar shelf[4];
static unsigned replaceSlot=0;
static void dropPreviews(){
 for(auto& slot:shelf)if(!slot.name.empty()){
  // Preserve the current spec while evicting a failed preview.
  slot.exchange();freeCars();slot.exchange();slot.name.clear();
 }
}
static bool fenceGrid(){
 return life46::fence();
}
static void stopGrid(){
 streamProps.release();propScene.release();
 movers.release();
 motor.stop();motor.~MotorSound();new(&motor) square::MotorSound();
 engine.session.reset();engine.ai.reset();freeCars();
}
static void releaseWorld();
// Index source must be GPU-addressable in a race (overflow draws use it
// directly). A showroom needs no road indices. Borrow this contiguous area
// only if the preview shelf is growing, with a full cold-load fallback.
static unique_ptr<u16[]> parked;
static unique_ptr<u8[]> parkedCity;
static void makePreviewRoom(unsigned required=2*1024*1024){
 if(worldKey==99||linearSpaceFree()>=required)return;
 if(idx&&!hostIndices&&indexCount&&!parked){
  parked.reset(new(nothrow) u16[indexCount]);
  if(parked){
   memcpy(parked.get(),idx,indexCount*2);linearFree(idx);idx=nullptr;
   careerTrace("index park free=%u",linearSpaceFree());
   if(linearSpaceFree()>=required)return;
  }
 }
 // Only the full shelf can require a second loan. All PICA consumers
 // of city vertices are inactive until prepareGrid restores the buffer.
 if(verts&&vertexBytes&&!parkedCity){
  parkedCity.reset(new(nothrow) u8[vertexBytes]);
  if(parkedCity){
   memcpy(parkedCity.get(),verts,vertexBytes);linearFree(verts);verts=nullptr;
   careerTrace("city park free=%u",linearSpaceFree());
   return;
  }
 }
 releaseWorld();
}
static void restoreIndices(){
 if(parkedCity){
  verts=(u8*)linearAlloc(vertexBytes);
  if(!verts){releaseWorld();return;}
  memcpy(verts,parkedCity.get(),vertexBytes);parkedCity.reset();
  careerTrace("city restore free=%u",linearSpaceFree());
 }
 if(!parked)return;
 idx=(u16*)linearAlloc(indexCount*2);
 if(!idx){releaseWorld();return;}
 memcpy(idx,parked.get(),indexCount*2);parked.reset();
 careerTrace("index restore free=%u",linearSpaceFree());
}
static bool showCar(const string& car){
 const auto start=svcGetSystemTick();
 if(!fenceGrid())return false;
 if(showcase){
  auto slot=find_if(begin(shelf),end(shelf),[](auto& x){return x.name.empty();});
  if(slot==end(shelf)){
   // With a full shelf, a cache hit swaps the requested car in place.
   slot=find_if(begin(shelf),end(shelf),[&](auto& x){return x.name==car;});
   if(slot==end(shelf)){
    slot=&shelf[replaceSlot++%std::size(shelf)];
    slot->exchange();freeCars();slot->exchange();slot->name.clear();
   }else{
    slot->exchange();slot->name=playerName;
    playerName=car;visualDir="romfs:/shop/"+car+"/";resourceChanged=true;
    careerTrace("preview %s swap",car.c_str());
    return true;
   }
  }
  slot->name=playerName;slot->exchange();
 }else {
  stopGrid();geometry.valid=false;
#ifdef BASELINE
  releaseWorld();
#else
  if(worldKey!=1)releaseWorld();
  else if(spare){linearFree(spare);spare=nullptr;}
#endif
 }
 if(!tunnel.ready)makePreviewRoom(6*1024*1024);
 if(!tunnel.ready&&!tunnel.load()){
  releaseWorld();
  if(!tunnel.load())return false;
 }
 showcase=true;playerName=car;gridCars=1;
 visualDir="romfs:/shop/"+car+"/";
 resourceChanged=true;
 for(auto& slot:shelf)if(slot.name==car){
  slot.exchange();slot.name.clear();
  careerTrace("preview %s cached ms=%u",car.c_str(),unsigned((svcGetSystemTick()-start)*1000/SYSCLOCK_ARM11));
  return true;
 }
 const string donor=car=="M3GTR"?nfsu::kM3Carrier:car;
 FILE* f=fopen(("romfs:/grids/1/"+donor+"/contact.bin").c_str(),"rb");
 if(!f)return false;
 square::Pack head,check;
 bool ok=square::block<false>(f,&head)&&head.signature==check.signature&&
         !memcmp(head.abi,check.abi,sizeof head.abi)&&square::block<false>(f,&engine.spec);
 fclose(f);
 if(!ok||(car=="M3GTR"&&!nfsu::apply_m3_handling(engine.spec,engine.error)))return false;
 // A cold preview needs its own linear buffers. Prefer the active preview
 // over a cached track, including when the heap is fragmented.
 makePreviewRoom();
#ifdef LOOP40
 const auto expected44=engine.spec;
 const bool inject44=car=="M3GTR"&&shelf[0].name.empty();
 if(inject44){shelf[0].name="Test";shelf[0].spec.handling.mass=5;}
#else
 constexpr bool inject44=false;
#endif
 if(inject44||!readCar(true)){
  freeCars();dropPreviews();releaseWorld();
#ifdef LOOP40
  if(inject44){
   if(engine.spec.handling.mass!=expected44.handling.mass||
      engine.spec.handling.centre_of_mass[2]!=expected44.handling.centre_of_mass[2])return false;
   careerTrace("fault44 garage spec retained");
  }
#endif
  if(!readCar(true))return false;
 }
#ifdef WORK_CHECK
 careerTrace("preview free=%u world=%u",linearSpaceFree(),worldKey);
#endif
 careerTrace("preview %s cold ms=%u",car.c_str(),unsigned((svcGetSystemTick()-start)*1000/SYSCLOCK_ARM11));
 return true;
}
static void releaseWorld(){
 streamProps.release();propScene.release();
 direction31.release();
 geometry.valid=false;wideUv.release();resident22.release();shelf22.release();textureDraw22.reset();cityClip.release();parked.reset();parkedCity.reset();indexCount=vertexBytes=0;
 if(worldKey!=99||!glints.source.empty()||!paving.surface.empty()){
  bool wet=glints.enabled;
  glints.release();paving.release();
  glints.~Glints();new(&glints) Glints();glints.enabled=wet;
  paving.~Paving();new(&paving) Paving();
 }
 for(auto& t:tex)if(t.data)C3D_TexDelete(&t);
 if(verts)linearFree(verts);
 if(idx&&!hostIndices)linearFree(idx);
 hostIndices.reset();capacity=baseCapacity;
 if(streamed)linearFree(streamed);
 if(spare)linearFree(spare);
 verts=nullptr;idx=streamed=spare=nullptr;loaded=streamCount=0;
 tex.clear();path.clear();snaps.clear();batches.clear();seq.clear();cars.clear();
 wideStart.clear();vector<u16>().swap(wideIds);sideEyes.clear();vector<u8>().swap(turnData);turnStart.clear();
  vector<u32>().swap(seq);vector<u16>().swap(skyIds);vector<u16>().swap(skyBefore);skyStart.clear();
 aims.clear();spans.clear();lists.clear();worldKey=99;
 // Large track vectors would otherwise retain the previous high-water
 // capacity while the next road and its visibility data are assembled.
 decltype(batches)().swap(batches);decltype(cars)().swap(cars);
 decltype(spans)().swap(spans);decltype(lists)().swap(lists);
 decltype(aims)().swap(aims);decltype(wideStart)().swap(wideStart);
 decltype(turnStart)().swap(turnStart);decltype(snaps)().swap(snaps);
}
// Rebuild the draw list only on a menu decision. A matching replacement
// masks its stock slot, including the plate and the muffler on rear swaps.
#include "accessories.h"
#include "stickers.h"
static unsigned closePart33(){
 if(!showcase||fe.screen!=Garage::ready||!fe.showParts()||
    fe.parts.page()!=nfsu::GaragePage::colors)return 0;
 return fe.parts.slot();
}
static bool applyLook(){
 auto& m=models[0];
 if(m.m3){
  if(m.revision==fe.revision)return !m.draws.empty();
  if(!fe.m3View||!nfsu::valid_m3_body(fe.m3body)||fe.m3body==nfsu::kM3Auto)return false;
  const unsigned code=fe.m3body>>3;
  const unsigned wing=code?code-nfsu::kM3RetiredWings:0;
  const unsigned bit=1u<<((fe.m3body&7)+(wing?8:0));
  m.draws.clear();
  bool shellSeen=false,wingSeen=!wing;
  for(auto b:m.all){
   const unsigned kits=(b.bank>>8)&65535u,spoiler=b.bank>>24;
   if((kits&&!(kits&bit))||(spoiler&&spoiler!=wing))continue;
   shellSeen|=kits!=0;wingSeen|=spoiler!=0;
   b.bank&=255;m.draws.push_back(b);
  }
  if(!shellSeen||!wingSeen)return false;
  m.revision=fe.revision;
  return true;
 }
 if(m.options.empty()||m.revision==fe.revision)return true;
 if(showcase&&!fenceGrid())return false;
 const auto preview=closePart33();
 const bool hideWheels=preview==39||(showcase&&fe.showParts()&&fe.lastFocus==16);
 const auto* hood=fe.dress[8]?campaign.catalog.tuning().find_part(playerName,8,fe.dress[8]):nullptr;
 if(!decals(m,preview==37||(hood&&hood->upgrade_level))||!brakes46(m,fe.brakeLevel)||
    !rims(m,fe.dress[17])||!underglow(m,fe.dress[116]))return false;
 films33::Keys selected{};
 for(unsigned j=0;j<4;++j){
  selected[j]=fe.dress[31+j];
  for(unsigned k=0;k<4;k++)selected[4+4*j+k]=fe.dress[42+4*j+k];
 }
 array<u32,120> active{};
 for(auto& label:m.options)if(label.slot<118&&label.key&&fe.dress[label.slot]==label.key)active[label.slot]=label.key;
 active[12]=preview==37?std::min(3u,unsigned(campaign.profile.ride.performance[2])):0;
 // Mesh-only tags for a bumper or kit's attached pipe. An installed
 // exhaust replaces that pipe, not the painted bumper or its plate.
 active[118]=active[15]?0:active[6];
 active[119]=active[15]||active[6]?0:active[2];
 m.draws.clear();
 for(auto b:m.all){
  auto& label=m.options[(b.bank>>8)&255];
  if(label.key!=active[label.slot])continue;
  if(active[12]&&label.slot==8)continue;
  if(hideWheels&&b.bank%16>=1&&b.bank%16<=4)continue;
  if(m.brakeStage&&b.bank%16>=5&&b.bank%16<=8)continue;
  if(label.slot==15&&!label.key&&(active[2]||active[6]))continue;
  // The kit exports its own shell, both bumpers, skirts and plate mounts.
  if(active[6]&&(label.slot==1||label.slot==2||label.slot==5||label.slot==10))continue;
  if(m.rimKey&&b.bank%16>=1&&b.bank%16<=4)continue;
  b.bank&=0xffff00ffu;m.draws.push_back(b);
 }
 if(m.draws.empty())return false;
 if(m.rimKey&&!hideWheels){
  auto first=find_if(m.draws.begin(),m.draws.end(),[](auto& b){return b.bank/16!=9&&b.tex>=2048;});
  m.draws.insert(first,m.wheels.begin(),m.wheels.end());
 }
 if(m.brakeStage)insertBrakes46(m);
 m.draws.insert(m.draws.end(),m.logos.begin(),m.logos.end());
 m.rearMap.clear();
 if(!active[6]&&!m.rear.empty()){
  // The editable mesh may have different wheels and live sponsor decals.
  // Match original rigid ranges only and leave runtime additions untouched.
  for(auto& b:m.draws){
   auto it=lower_bound(m.all.begin(),m.all.end(),b.first,[](const Batch& a,u32 f){return a.first<f;});
   m.rearMap.push_back(it!=m.all.end()&&it->first==b.first&&it->n==b.n&&it->tex==b.tex?
                       unsigned(it-m.all.begin()):~0u);
  }
 }
 for(unsigned slot=37;slot<=41;slot++)
  m.finishes[slot-37]=campaign.paintColor(playerName,fe.dress[slot],slot);
 u32 color=fe.previewRgb;
 if(m.prior!=color||m.applied!=selected){
  auto& t=paint[m.skin];
  auto out=static_cast<u16*>(t.data);
  if(!color)memcpy(out,m.original.data(),m.original.size()*2);
  else{
   u16 lut[256]{};
   for(unsigned i=1;i<256;i++){
    auto channel=[&](unsigned shift){return (((color>>shift)&255)*i*31+32512)/65025;};
    lut[i]=(channel(0)<<11)|(channel(8)<<6)|(channel(16)<<1);
   }
   for(unsigned i=0;i<m.weights.size();++i){
    const auto v=m.original[i];const unsigned w=m.weights[i];
    out[i]=w?lut[w]|(v&1):v;
   }
  }
  ifstream atlas,prize;
  m.vinylKey=0;
  for(unsigned j=0;j<4;j++){
   auto key=selected[j];if(!key)continue;
   if(auto* row=films33::find(playerName,key)){
    auto& source=row->extra?prize:atlas;
    if(!source.is_open())source.open(row->extra?stylePath46:"romfs:/layers33.bin",ios::binary);
    u32 colors[3]={255,255<<8,255<<16};
    for(unsigned k=0;k<3;k++){
     const unsigned slot=42+4*j+k;
     if(auto tint=campaign.paintColor(playerName,fe.dress[slot],slot))colors[k]=tint;
    }
    if(!films33::draw(source,*row,out,colors))return false;
   }else if(hasModel(playerName,31+j,key,0)){
    if(!vinyl(out,key))return false;
   }else continue;
   m.vinylKey=key;
  }
  C3D_TexFlush(&t);m.prior=color;m.applied=selected;
 }
 m.revision=fe.revision;
#ifdef SCRIPT
 careerTrace("decals count=%u",unsigned(m.logos.size()));
 careerTrace("accessories rim=%u tint=%u light=%u vinyl=%u",unsigned(m.rimKey),unsigned(fe.dress[115]),unsigned(m.lightKey),unsigned(m.vinylKey));
 careerTrace("appearance color=%08x draws=%u front=%u rear=%u hood=%u wing=%u skirts=%u",
  unsigned(color),unsigned(m.draws.size()),unsigned(active[1]),unsigned(active[2]),unsigned(active[8]),
  unsigned(active[11]),unsigned(active[10]));
#endif
 return true;
}
static bool loadField(unsigned key){
 const bool change=key!=worldKey;
 if(change)releaseWorld();
 if(!overlay.init()){engine.error="hud";return false;}
 if(change){
  if(!load()){engine.error="world "+to_string(loaded);return false;}
  worldKey=key;
 }
 careerTrace("world %u free=%u reused=%u",key,linearSpaceFree(),unsigned(!change));
 const auto* layout31=league::find(raceNumber,roundNumber);
 if(!layout31||!direction31.select(key,layout31->direction)){engine.error="route scenery";return false;}
 careerTrace("direction31 %u %u %u %u",key,layout31->direction,direction31.active,unsigned(direction31.parts.size()));
#if defined(TEST32) && defined(TEST_LOOK33)
 if(raceNumber&&playerName=="MIATA"){
  fe.dress[1]=4256714730u;
  fe.dress[2]=4174857418u;
  fe.dress[7]=1055331545u;
  fe.dress[8]=3285689574u;
  fe.dress[10]=3983186015u;
  fe.dress[11]=3832476250u;
  fe.dress[13]=2979242280u;
  fe.dress[14]=3235186203u;
  fe.dress[15]=3711569786u;
  fe.dress[17]=1750845793u;
  fe.dress[31]=16u;
  fe.dress[32]=711u;
  fe.dress[33]=19157u;
  fe.dress[34]=49178272u;
  fe.dress[115]=3605821141u;fe.dress[116]=1605432273u;
  fe.dress[38]=3989674629u;fe.dress[40]=586139296u;
  fe.dress[42]=3108962446u;
  ++fe.revision;
 }
#endif
 const bool styled=raceNumber&&(engine.m3||fe.brakeLevel||square::fleetPlayer(playerName)||fe.previewRgb||fe.dress[7]||fe.dress[13]||fe.dress[14]||fe.dress[15]||any_of(fe.dress.begin()+38,fe.dress.begin()+42,[](auto x){return x!=0;})||fe.dress[1]||fe.dress[6]||fe.dress[2]||fe.dress[8]||fe.dress[10]||fe.dress[11]||fe.dress[17]||fe.dress[115]||fe.dress[116]||fe.dress[31]||fe.dress[32]||fe.dress[33]||fe.dress[34]||any_of(fe.dress.begin()+59,fe.dress.begin()+115,[](auto x){return x!=0;}));
 load26::page.pulse();
 if(!readCar(false,styled)){engine.error="cars "+to_string(linearSpaceFree());return false;}
 if(gridCars>1&&!readLevels()){engine.error="levels";return false;}
 if(gridCars>1&&!readShell()){engine.error="shell";return false;}
 if(styled&&!trimGridPaint()){engine.error="grid paint";return false;}
 // Move immutable track and rival buffers out of linear RAM first.
 // Loading the replacement beforehand exhausts linear RAM on Olympic.
 load26::page.pulse();
 if(!warmTextures(change)){engine.error="detail";return false;}
 if(!loadGridLamps39(styled)){engine.error="lamps";return false;}
 if(styled){
  models[0]={};
  if(!readCar(true)||!applyLook()){engine.error="body";return false;}
 }
 if(!spare&&streamed&&(!hostIndices||linearSpaceFree()>capacity*2+1600*1024))spare=(u16*)linearAlloc(capacity*2);
 shelf22.setup();careerTrace("grid free=%u double=%d",linearSpaceFree(),int(spare!=nullptr));
 return true;
}
// Read only the selected index and vertex spans from the installed road
// archive. Nothing is read during frame preparation or GPU submission.
static bool loadStreamProps46(){
 unique_ptr<FILE,int(*)(FILE*)> file(nullptr,fclose);
 unsigned current=0;
 auto read=[&](unsigned road,unsigned offset,void* data,unsigned n){
  if(road!=current){
   current=road;
   file.reset(fopen(("ug28:/"+to_string(road)+"/square.bin").c_str(),"rb"));
   if(file)setvbuf(file.get(),nullptr,_IOFBF,8192);
  }
  return file&&!fseek(file.get(),offset,SEEK_SET)&&fread(data,1,n,file.get())==n;
 };
 try{
  bool ok=streamProps.load(roadKey,tex.size(),read);
  if(!ok&&streamProps.memoryMiss){
   // The grid is fenced. Keep the full scene on the serialized path.
   shelf22.release();
   if(spare){linearFree(spare);spare=nullptr;}
   ok=streamProps.load(roadKey,tex.size(),read);
  }
  if(ok){
   if(!streamProps.actors.empty()){
    streamProps.bind(*engine.session);
    careerTrace("streamed props road=%u actors=%u",roadKey,unsigned(streamProps.actors.size()));
   }
   return true;
  }
 }catch(const bad_alloc&){}
 streamProps.release();careerTrace("streamed props unavailable road=%u",roadKey);
#ifdef NFSU_3DS_EDITION
 return false;
#else
 return true;
#endif
}
static bool prepareGrid(){
 geometry.valid=false;
 if(!fenceGrid())return false;
 load26::page.run();
 tunnel.release();stopGrid();dropPreviews();showcase=false;
 // A changing grid has already destroyed the session. Give its contact
 // course and crash geometry back before allocating another track. The
 // tournament traffic stream is separate and persists through this boundary.
 engine.~Drive();new(&engine) square::Drive();

 if(!selectGrid(fe.previewCar())){engine.error="field";return false;}
 unsigned key=roadKey;
 if(worldKey==key)restoreIndices();
 const bool cached=worldKey==key;
 if(!loadField(key)){
  if(!cached)return false;
  // The old track layout can fragment linear RAM. Retry once from empty.
  freeCars();releaseWorld();
  if(!loadField(key))return false;
 }
 load26::page.pulse();
 if(!initEngine()){engine.error="simulation "+engine.error;return false;}
 if(!propScene.bind(*engine.session)){
  // Already fenced above. Keep every draw if optional mirrors won the
  // last linear allocation on a heavily dressed grid.
  shelf22.release();
  if(spare){linearFree(spare);spare=nullptr;}
  if(!propScene.bind(*engine.session)){engine.error="prop index memory";return false;}
 }
 const u64 worldReady=svcGetSystemTick();
 load26::page.pulse();
 if(!movers.load(engine.motionKey())){movers.release();engine.error="moving scenery";return false;}
 bool audio=outputReady&&motor.start(music,unsigned(engine.tune.engine_a),engine.tune.induction,
   raceNumber&&!engine.m3?campaign.profile.ride.turbo_brand:-1,unsigned(engine.grid.traffic.size()),engine.m3);
 if(audio){
  unsigned loaded=motor.rivals.load("romfs:/",engine);
  careerTrace("engine rivals %u/%u",loaded,unsigned(engine.grid.racers.size()));
 }
 const auto loadUs=(svcGetSystemTick()-worldReady)*1000000ULL/SYSCLOCK_ARM11;
 // Existing grid assets have priority. Bind before the first world tick
 // without including optional donor reads in the simulation clock.
 if(!loadStreamProps46()){engine.error="streamed props";return false;}
 if(!engine.firstStep(loadUs))return false;
 careerTrace("race audio music=%d motor=%d fx=%d",int(music.worker!=nullptr),int(audio),int(motor.fx.ready));
 resourceChanged=true;
 return true;
}
