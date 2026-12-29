// Included in Effects. The mixing thread consumes these slots only after
// the current simulation step has joined. No bank reads from tick/render.
 struct TrafficVoices {
  audio::TrafficAudioController controller;
  audio::TrafficAudioPosition position;
  unsigned generation=0;bool active=false;
  Group group[2];
 };
 vector<TrafficVoices> trafficVoices;
 Sample environment[9];
 audio::TurboSoundTuning tune33{};
 static vector<uint8_t> soundBytes(const string& path,unsigned limit=1024*1024){
  ifstream f(path,ios::binary|ios::ate);
  auto n=f.tellg();if(n<=0||n>limit)return {};
  vector<uint8_t> bytes(static_cast<size_t>(n));
  if(!f.seekg(0)||!f.read((char*)bytes.data(),bytes.size()))return {};
  return bytes;
 }
 vector<uint8_t> variantBank(const string& root,const string& car,unsigned level,int brand){
  if(root.empty()||level>3)return {};
  for(const auto& r:layout50::turbos)if(car==r.name){
   auto b=soundBytes(root+audio::turbo_sound_bank(level,brand));
   if(!b.empty()){
    ifstream file(root+"Global/GLOBALB.BUN",ios::binary);
    uint8_t tuning[20];
    if(!file.seekg(r.offset+100*level)||!file.read(reinterpret_cast<char*>(tuning),sizeof tuning))
      throw runtime_error("turbo tuning unreadable");
    tune33=audio::turbo_sound_tuning(tuning,sizeof tuning);
   }
   return b;
  }
  return {};
 }
 void loadTraffic(const string& root,unsigned count){
  if(!count||root.empty()||count>nfsu::kRaceTrafficCapacity)return;
  try{
   auto bytes=soundBytes(root+"Sound/IG_GLOBAL/ENV_COMMON_MB.abk",banks.traffic);
   if(bytes.empty())return;
   auto bank=audio::parse_abk(bytes);
   for(auto& a:bank.samples){
    if(!(a.index>=1&&a.index<=3)&&!(a.index>=6&&a.index<=8))continue;
    if(!a.frames||a.frames>180000||a.channels!=1||!a.rate||a.rate>maxTrafficHz)return;
    auto& c=environment[a.index];c.rate=a.rate;c.begin=a.loop_start;c.end=a.loop_end;
    c.data.resize(a.frames);size_t pos=0;
    audio::decode_bank_sample(bytes,a,[&](const uint8_t* src,size_t n){
     if(n%2||pos+n/2>c.data.size())throw runtime_error("traffic clip");
     memcpy(c.data.data()+pos,src,n);pos+=n/2;
    });
    if(pos!=c.data.size()||c.end>pos||(c.end&&c.begin>=c.end))return;
   }
   trafficVoices.resize(count);
   audio::EngineAudioGraph graph;graph.load_effect(bytes);
   for(auto& actor:trafficVoices)for(auto& voice:actor.group){
    voice.graph=graph;voice.params.resize(5);
   }
  }catch(...){trafficVoices.clear();}
 }
 void trafficTick(const RaceSession& s){
  if(trafficVoices.empty())return;
  auto vec=[](auto v){return std::array<float,3>{{float(v.x),float(v.y),float(v.z)}};};
  const auto* fleet=s.traffic();const auto& human=s.car();
  for(unsigned i=0;i<trafficVoices.size();++i){
   auto& voice=trafficVoices[i];unsigned base=24+2*i;
   if(!fleet||i>=fleet->actors().size()||!fleet->actors()[i].active||
       s.timing().outcome!=nfsu::RaceOutcome::running){
    if(voice.active){channels[base]={};channels[base+1]={};voice.active=false;}
    continue;
   }
   const auto& actor=fleet->actors()[i];
   if(!voice.active||voice.generation!=actor.activations){
    voice.controller={};voice.position={};voice.generation=actor.activations;voice.active=true;
    for(auto& g:voice.group)g.reset();
    channels[base]={};channels[base+1]={};
   }
   audio::TrafficAudioInput in;
   in.position=vec(actor.car.position);in.velocity=vec(actor.car.velocity);
   in.human_position=vec(human.position);in.human_velocity=vec(human.velocity);
   in.human_forward=vec(s.telemetry().model.forward);
   in.human_speed=human.owner_speeds.forward;in.car_type=actor.setup.car_type;in.drag=s.is_drag();
   in.dt=float(s.world_frame_seconds());
   voice.position.tick(in.position,in.human_position,vec(s.camera().eye),vec(s.camera().forward),in.dt*1000);
   in.gain=voice.position.gain;in.pan=voice.position.pan;in.doppler=voice.position.doppler;
   in.global_gain=22000+((29490*10767)>>15);
   in.pass_complete=voice.controller.pass.live&&!channels[base+1].src;
   voice.controller.tick(in,random);
   for(unsigned j=0;j<2;j++){
    auto& g=voice.group[j];auto& cue=j?voice.controller.pass:voice.controller.horn;
    if(cue.stop||cue.start){channels[base+j]={};g.reset();}
    if(!cue.live)continue;
    g.params[0]=cue.event;g.params[1]=cue.gain;g.params[2]=cue.pitch;
    g.params[3]=cue.pan;g.params[4]=cue.flags;
    run(g,base+j,environment,8);
   }
  }
 }
