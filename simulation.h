// Render an immutable presentation frame while the world takes the next input.
// Never read the live session on the render thread until the barrier.
struct StagedScene {
 nfsu::ChaseCameraView camera{};
 struct Actor {
  VehicleImage state;
  ModelImage spec;
  nfsu::CarAnimationState anim;
  unsigned id=0;
 } actors[4+nfsu::kRaceTrafficCapacity];
 unsigned n=0;
 float distance=0;
 bool boosting=false;float lens=0;
 void capture(){
  lens=0;
#ifdef WORK_CHECK
  static bool once=false;
  if(!once){
   once=true;
   careerTrace("image old=%u new=%u",unsigned(sizeof(nfsu::VehicleState)+sizeof(nfsu::VehicleSpec)),unsigned(sizeof(VehicleImage)+sizeof(ModelImage)));
  }
#endif
  if(fe.screen==Garage::ready){
   n=1;camera={};distance=0;boosting=false;
   auto& a=actors[0];a.id=0;a.state={};a.state.orientation.w=1;
   const auto& com=engine.spec.handling.centre_of_mass;
   a.state.position={square::ox+com[0],square::oy+com[1],tunnel.height()+com[2]};
   a.anim={};a.spec.read(engine.spec);
   for(int k=0;k<4;k++)a.anim.wheel_phase[k]=float(tunnel.phase)*(6.283185307f/65536);
   return;
  }
  auto& s=*engine.session;
  movers.capture(s);
  if(s.is_drift())for(auto& row:s.drift_competition().standings())if(!row.actor)driftScore=unsigned(max(0.f,row.score));
  n=0;camera=s.camera();distance=progress;boosting=s.nitrous_boosting();
  auto save=[&](unsigned id,const auto& state,const auto& spec,const auto& anim){
   auto& dst=actors[n++];dst.id=id;dst.state.read(state);dst.spec.read(spec);dst.anim=anim;
  };
  if(fe.screen!=Garage::ready){
   if(auto t=s.traffic()){
    unsigned id=firstTraffic;
    for(auto& a:t->actors()){
     if(id-firstTraffic<engine.grid.traffic.size()&&a.active)save(id,a.car,a.setup.spec,a.animation);
     ++id;
    }
   }
   for(unsigned i=0;i<s.rival_count()&&i<3;i++){
    // Body and road lighting share this snapshot. Keep the simulation
    // ID when an eliminated rival blinks or disappears.
    if(!s.actor_visible(i+1))continue;
    auto& r=s.rival(i);save(i+1,r.car(),r.spec(),r.animation());
   }
  }
  auto& p=engine.opening;
  p.frame(s,square::ox,square::oy);
  save(0,s.car(),s.spec(),s.animation());
  if(p.crowd&&s.start_cinematic()){
   nfsu::OrbitCamera shot;nfsu::CameraFrame image;string message;
   if(p.crowd->camera(s,shot,640,480)&&nfsu::make_camera_frame(shot,640,480,image,message)){
    camera.eye={image.eye.x,-image.eye.z,image.eye.y};
    camera.forward={image.forward.x,-image.forward.z,image.forward.y};
    camera.up={image.up.x,-image.up.z,image.up.y};
    lens=2*atanf(1.f/float(image.focal_y));
   }
   if(s.is_drift()){
    nfsu::VehicleState placed;
    if(p.crowd->car(s,placed,&actors[n-1].anim))actors[n-1].state.read(placed);
   }
  }else if(p.crowd&&s.is_drift()&&p.id==2333){
   releasedDriftWheels46(s.spec().handling.wheels,s.animation(),actors[n-1].anim);
  }
  if(fe.finishing){
   finishHud(atlas,fe.finishPhase.observe(true),hudData,
       nfsu::race_over_message(s.timing().racers[0],engine.drag(),atlas));
   overlay.mapFrame.quads=0;
  }else if(fe.race())overlay.gather(fe.metric,fe.visible);
 }
};
static StagedScene scene;
struct SolverThread {
 Thread worker=nullptr;
 LightEvent task{},done{};
 float dt=0;u32 keys=0;int axis=0;
 bool stop=false,good=true,busy=false,threw=false;
 u64 elapsed=0;
 void solve()noexcept{
  const auto start=svcGetSystemTick();
  try{good=moveCar(dt,keys,axis);}
  catch(...){good=false;threw=true;}
  elapsed=svcGetSystemTick()-start;
 }
 static void loop(void* ptr){
  auto& c=*static_cast<SolverThread*>(ptr);
  while(true){
   LightEvent_Wait(&c.task);
   if(c.stop)return;
   c.solve();
   LightEvent_Signal(&c.done);
  }
 }
 void init(){
  LightEvent_Init(&task,RESET_ONESHOT);LightEvent_Init(&done,RESET_ONESHOT);
  s32 priority=0x30;svcGetThreadPriority(&priority,CUR_THREAD_HANDLE);
  worker=threadCreate(loop,this,1024*1024,priority,2,false);
  note("solver thread",int(worker!=nullptr));
 }
 void launch(float delta,u32 held,int stick){
  elapsed=0;good=true;threw=false;
  if(!fe.race()||paused)return;
  dt=delta;keys=held;axis=stick;
  if(worker){
   busy=true;
   LightEvent_Signal(&task);
  }else solve();
 }
 void join(){
  if(busy){LightEvent_Wait(&done);busy=false;}
  if(!good){note("drive error",engine.frame);note(engine.error.c_str(),-2);paused=true;}
 }
 void close(){
  if(!worker)return;
  join();stop=true;LightEvent_Signal(&task);threadJoin(worker,U64_MAX);threadFree(worker);worker=nullptr;
 }
};
static SolverThread solver;
