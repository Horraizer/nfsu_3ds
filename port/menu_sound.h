// Original frontend cues. Leave channels 0-2 to music, engine and speech.
// The legacy driver assigns those roles to its first three and last voices.
struct MenuSound {
 struct Sample{u32 hz=0,bytes=0;u8* data=nullptr;};
 Sample samples[7];
 ndspWaveBuf wave{};
 int channel=-1;bool legacy=false;
 void stop(){
  if(channel<0)return;
  if(legacy){square::AudioGuard guard;CSND_SetPlayState(channel,0);csndExecCmds(true);}
  else {ndspChnWaveBufClear(channel);ndspChnReset(channel);}
  channel=-1;
 }
 void release(){
  stop();
  for(auto& s:samples)if(s.data){linearFree(s.data);s={};}
 }
 bool load(){
  ifstream in("romfs:/menu.dat",ios::binary);
#if NFSU_3DS_EDITION == 1
  constexpr unsigned cueRate=32000;
#elif NFSU_3DS_EDITION == 2
  constexpr unsigned cueRate=32028;
#elif NFSU_3DS_EDITION == 3
  constexpr unsigned cueRate=48000;
#else
  constexpr unsigned cueRate=44100;
#endif
  for(auto& s:samples){
   if(!in.read((char*)&s.hz,4)||!in.read((char*)&s.bytes,4)||s.hz!=cueRate||
      !s.bytes||s.bytes>49152||s.bytes%4){release();return false;}
   s.data=(u8*)linearAlloc(s.bytes);
   if(!s.data||!in.read((char*)s.data,s.bytes)||R_FAILED(GSPGPU_FlushDataCache(s.data,s.bytes))){release();return false;}
  }
  return true;
 }
 void emit(int i){
  if(i<0||i>=7||!samples[i].data||(!music.legacy&&!music.initialized))return;
  auto& s=samples[i];stop();legacy=music.legacy;
  if(legacy){
   int count=0;
   for(int ch=0;ch<32;++ch)if((csndChannels&(1u<<ch))&&ch!=music.channels[0]&&ch!=music.channels[1]){
    if(++count==2)channel=ch;
   }
   if(count<3){channel=-1;return;}
   square::AudioGuard guard;
   if(csndPlaySound(channel,SOUND_ONE_SHOT|SOUND_FORMAT_16BIT|SOUND_LINEAR_INTERP,
                    s.hz,.5f,0.f,s.data,s.data,s.bytes)!=0){channel=-1;return;}
  }else{
   channel=3;ndspChnReset(channel);ndspChnSetRate(channel,s.hz);
   ndspChnSetFormat(channel,NDSP_FORMAT_MONO_PCM16);ndspChnSetInterp(channel,NDSP_INTERP_LINEAR);
   float mix[12]={.5f,.5f};ndspChnSetMix(channel,mix);
   wave={};wave.data_vaddr=s.data;wave.nsamples=s.bytes/2;ndspChnWaveBufAdd(channel,&wave);
  }
#ifdef SCRIPT
  careerTrace("menu cue=%d bytes=%u channel=%d",i,unsigned(s.bytes),channel);
#endif
 }
};
static MenuSound clicks;
