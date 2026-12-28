#pragma once
// The game thread is the only reader. Match the libctru HID PAD slot
// convention (libctru/source/services/hid.c, hidScanInput). When a full
// press and release happened between renders, keep that edge for one
// physics step. Never stretch a held button across a sampled release.
struct RaceKeys {
 static constexpr unsigned pedals=KEY_A|KEY_R|KEY_L|KEY_B|KEY_Y|KEY_DUP;
 static constexpr unsigned gas=KEY_A|KEY_R,brake=KEY_B|KEY_L;
 static constexpr unsigned horizontal=KEY_DLEFT|KEY_DRIGHT;
 static constexpr unsigned shifts=KEY_DUP|KEY_DDOWN;
 static constexpr unsigned recoverable=pedals|shifts|horizontal|KEY_ZL|KEY_ZR;
 unsigned last=0,stamp=0,previous=0,pending=0;
 bool active=false,view=false;
 // Keep the chronological rises from a single coherent PAD or IR ring.
 unsigned edges[8]{},edgeCount=0;
 unsigned queue[16]{},head=0,size=0,lastShift=0;
 unsigned consumed=0,shifted=0;
 void shiftsFrom(const RaceKeys& samples,unsigned down,bool drag){
  const unsigned up=drag?KEY_DUP:KEY_ZR,back=drag?KEY_DDOWN:KEY_ZL;
  auto push=[&](unsigned hits){
   if(!(hits&(up|back))||size==16)return;
   queue[(head+size++)%16]=(hits&up)?KEY_DUP:KEY_DDOWN;
  };
  unsigned seen=0;
  for(unsigned i=0;i<samples.edgeCount;i++){
   seen|=samples.edges[i];push(samples.edges[i]);
  }
  // Physical sampled down is also present in the ring on most frames.
  push(down&~seen);
 }
 unsigned nextShift(){
  if(!size||lastShift==queue[head])return lastShift=0;
  lastShift=queue[head];head=(head+1)%16;--size;return lastShift;
 }
 void reset(){*this={};}
 template<class Word>unsigned recover(volatile const Word* mem,unsigned held,unsigned base=10,unsigned mask=recoverable){
  edgeCount=0;
  if(!mem){active=false;return 0;}
  const unsigned id=mem[4],tag=mem[0];
  if(id>7||(!id&&tag==mem[2])){active=false;return 0;}
  unsigned hits=0;
  if(active){
   unsigned n=(id-last)&7;
   if(tag!=stamp&&id>=last)n=8;
   unsigned prev=previous;
   for(unsigned j=n;j>0;--j){
    const unsigned cur=mem[base+4*((id+1-j)&7)];
    const unsigned edge=cur&~prev&mask;
    if(edge)edges[edgeCount++]=edge;
    if(edge&horizontal)hits&=~horizontal;
    // Separate taps have an order. Preserve a real chord only if both
    // pedals were down together when the last pedal rose.
    if(edge&(gas|brake)){
     hits&=~(gas|brake);
     hits|=cur&(gas|brake);
    }
    hits|=edge;prev=cur;
   }
  }
  if(mem[4]!=id||mem[0]!=tag||((mem[base+4*id]^held)&mask)){
   active=false;edgeCount=0;return 0;
  }
  last=id;stamp=tag;active=true;previous=held;
  return hits&mask&~held;
 }
 void collect(unsigned pressed,unsigned held,bool drag){
  const unsigned mask=(pedals|horizontal)&~(drag?shifts:0u);
  if(pressed&horizontal)pending&=~horizontal;
  if(pressed&(gas|brake))pending&=~(gas|brake);
  pending|=pressed&mask;
  if(held&horizontal)pending&=~horizontal;
  // Do not combine mutually exclusive stale inputs with new requests.
  if((held&(KEY_A|KEY_R))&&!(held&(KEY_B|KEY_L)))pending&=~(KEY_B|KEY_L);
  if((held&(KEY_B|KEY_L))&&!(held&(KEY_A|KEY_R)))pending&=~(KEY_A|KEY_R);
 }
 unsigned step(unsigned held){unsigned mask=held|pending;pending=0;return consumed=mask;}
};
static RaceKeys raceKeys,irKeys;

// The raw PAD ring is read before this filter. A new rise after a real
// release between polls is a fresh request even if the key is held again.
struct RaceCarry {
 unsigned blocked=0;
 void filter(bool driving,unsigned& held,unsigned& down,unsigned& taps,const RaceKeys& pad){
  if(!driving)blocked=held&(KEY_A|KEY_B|KEY_Y|KEY_DLEFT|KEY_DRIGHT|KEY_DUP|KEY_DDOWN|KEY_CSTICK_UP);
  else{
   for(unsigned i=0;i<pad.edgeCount;++i)blocked&=~pad.edges[i];
   blocked&=held;
  }
  held&=~blocked;down&=~blocked;taps&=~blocked;
 }
};
static bool manualRequest(float delta,unsigned held,int axis,bool drag,unsigned shifts,unsigned pending){
 return delta>0&&(std::abs(axis)>3000||shifts||pending||
   (held&(KEY_A|KEY_B|KEY_R|KEY_L|KEY_DUP|KEY_Y|KEY_DLEFT|KEY_DRIGHT|KEY_CSTICK_UP))||
   (drag&&(held&KEY_DDOWN)));
}
static int stickValue(int x){
 return std::clamp(int(x*32767/148),-32767,32767);
}
// Match the original pad's useful travel in drift. Dolphin controller
// sweeps are stored in gctest/lab/axis. The hardware has more samples
// than the original calibrated byte. Interpolate across its useful
// range instead of replaying its small ADC reversals or hysteresis.
// Return a virtual axis, not a second filtered steering command.
static int driftAxis(int x){
 const int dx=std::clamp(x,-148,148);
 const int magnitude=dx<0?-dx:dx;
 // The first accepted step on both sides is about 26/148. A full
 // request arrives near 101/148. The GC byte uses 128 for center.
 if(magnitude<26)return 0;
 const int step=std::min(75,magnitude-26);
 const int units=dx<0?6+(119*step+37)/75:5+(123*step+37)/75;
 const int axis=3000+(units*27000+64)/128;
 return dx<0?-axis:axis;
}
static void applyShift(nfsu::GamepadFrame& f,unsigned& latch){
 if(latch&KEY_DUP)f.pads[0].buttons|=nfsu::gamepad_button_bit(nfsu::GamepadButton::shoulder_right);
 if(latch&KEY_DDOWN)f.pads[0].buttons|=nfsu::gamepad_button_bit(nfsu::GamepadButton::face_east);
 latch=0;
}
static nfsu::GamepadFrame racePad(unsigned buttons,int x,bool drag,bool drift){
 if(buttons&KEY_DLEFT)x=-148;
 if(buttons&KEY_DRIGHT)x=148;
 const bool hand=!drag&&((buttons&KEY_DUP)||(drift&&(buttons&KEY_Y)));
 auto input=square::pad(drift?driftAxis(x):stickValue(x),buttons&(KEY_A|KEY_R),buttons&(KEY_B|KEY_L),hand);
 if(!drift&&(buttons&KEY_Y))
  input.pads[0].buttons|=nfsu::gamepad_button_bit(nfsu::GamepadButton::shoulder_left);
 if(buttons&KEY_CSTICK_UP)input.pads[0].buttons|=nfsu::gamepad_button_bit(nfsu::GamepadButton::select);
 return input;
}
