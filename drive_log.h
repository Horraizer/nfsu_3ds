// Store quarter-second samples in RAM. Only touch the card between runs.
// This is the previous completed GPU frame and the current solver interval.
struct DriveLog {
 struct Row {
  unsigned ms,frames,world,slowUs,gpuUs,simUs,stage,gas,brake,assist;
  unsigned buttons,consumed,shifted;
  int kph10,rpm,gear,throttle,braking,hand,stick,wheel,slip,combo,pts;
 };
 static constexpr unsigned cap=1024, limit=8;
 Row first[cap]{};
 std::unique_ptr<Row[]> extra[limit-1];
 unsigned dropped=0,writeFailures=0;
 Row& at(unsigned i){
  return i<cap?first[i]:extra[i/cap-1][i%cap];
 }
 bool room(){
  if(count==cap*limit)return false;
  if(count<cap||count%cap)return true;
  auto& block=extra[count/cap-1];
  if(!block&&!dropped)block.reset(new(std::nothrow) Row[cap]);
  return bool(block);
 }
 unsigned lastInput=0;
 unsigned count=0,event=0,round=0,segment=0,frames=0,lastWorld=0,slow=0,gpu=0,sim=0;
 u64 active=0,next=0;
 void flush(){
  if(count){
   char path[96];
   // Opt-in rolling log. Never overwrite the old diagnostic files.
   static unsigned cursor=unsigned(osGetTime()/1000)%16;
   snprintf(path,sizeof path,"sdmc:/ug40-log-%02u.csv",cursor++%16);
   FILE* f=fopen(path,"wb");
   if(f)fprintf(f,"# event=%u round=%u segment=%u\n",event,round,segment++);
   bool saved=false;
   if(f){
    fputs("ms,frames,world,maxFrameUs,maxGpuUs,maxSolverUs,stage,gas,brake,assist,kph10,rpm,gear,throttlePct,brakePct,hand,stick,wheelWord,slip1e4,phase,points,buttons,appliedKeys,shiftPulse\n",f);
    for(unsigned i=0;i<count;++i){
     const auto& r=at(i);
     fprintf(f,"%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%u,%u,%u\n",r.ms,r.frames,r.world,r.slowUs,r.gpuUs,r.simUs,r.stage,r.gas,r.brake,r.assist,r.kph10,r.rpm,r.gear,r.throttle,r.braking,r.hand,r.stick,r.wheel,r.slip,r.combo,r.pts,r.buttons,r.consumed,r.shifted);
    }
    if(dropped)fprintf(f,"# omitted=%u\n",dropped);
    const bool ok=!ferror(f);
    saved=fclose(f)==0&&ok;
   }
   if(!saved)++writeFailures;
   if(!saved||dropped)careerTrace("log33 incomplete saved=%d dropped=%u",int(saved),dropped);
  }
  for(auto& block:extra)block.reset();
  dropped=lastInput=0;
  active=next=count=frames=lastWorld=slow=sim=gpu=0;
 }
 void sample(u64 gap,u32 keys,u64 solverTicks,float gpuMs,int stick){
  if(count&&(event!=raceNumber||round!=roundNumber||engine.frame<lastWorld))flush();
  const auto& state=engine.session->car();
  const unsigned input=keys&(KEY_R|KEY_A|KEY_L|KEY_B|KEY_DUP|KEY_DDOWN|KEY_ZL|KEY_ZR|KEY_Y|KEY_DLEFT|KEY_DRIGHT);
  const bool changed=count&&(at(count-1).consumed!=raceKeys.consumed||at(count-1).shifted!=raceKeys.shifted);
  if(!changed&&count&&input==lastInput&&!(keys&(KEY_A|KEY_R|KEY_L|KEY_B|KEY_Y|KEY_DUP|KEY_DLEFT|KEY_DRIGHT))&&
     abs(stickValue(stick))<=3000&&state.owner_speeds.magnitude<.15&&engine.session->timing().go_valid&&
     (!at(count-1).gas&&!at(count-1).brake&&!at(count-1).hand&&at(count-1).kph10<6)){
   active+=gap;++frames;return;
  }
  event=raceNumber;round=roundNumber;lastWorld=engine.frame;
  active+=gap;++frames;
  auto us=[](u64 ticks){return unsigned(ticks*(1000000./SYSCLOCK_ARM11));};
  slow=max(slow,us(gap));sim=max(sim,us(solverTicks));gpu=max(gpu,unsigned(max(0.f,gpuMs)*1000));
  if(!changed&&count&&active<next&&lastInput==input&&at(count-1).hand==int(engine.session->telemetry().model.handbrake))return;
  lastInput=input;next=active+u64(SYSCLOCK_ARM11)/4;
  if(!room()){++dropped;return;}
  const auto& s=*engine.session;
  const auto& m=s.telemetry().model;
  at(count++)={unsigned(active*1000/SYSCLOCK_ARM11),frames,lastWorld,slow,gpu,sim,unsigned(s.timing().stage),
   unsigned(bool(keys&(KEY_A|KEY_R))),unsigned(bool(keys&(KEY_B|KEY_L))),unsigned(automatic),input,raceKeys.consumed,raceKeys.shifted,
   int(s.car().owner_speeds.magnitude*36+.5),int(s.car().engine_rpm+.5),int(s.car().gear),
   int(100*m.throttle+.5),int(100*m.brake+.5),int(m.handbrake),stick,int(s.steering_result().angle),
   int(s.car().owner_slip_angle*10000),s.is_drift()?int(s.style().item(0).phase):-1,s.is_drift()?int(s.style().item(0).points):0};
  slow=gpu=sim=0;
 }
};
static DriveLog driveLog;
