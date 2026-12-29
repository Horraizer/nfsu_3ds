#pragma once
#include "nfsu/audio.h"
#include <3ds.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <array>
namespace square {
// Music and engine commands share libctru's CSND command buffer.
inline LightLock audioLock;
struct AudioGuard {
    AudioGuard(){LightLock_Lock(&audioLock);}
    ~AudioGuard(){LightLock_Unlock(&audioLock);}
};
struct Player {
    static constexpr unsigned buffers=18,bytes=4096*4;
    static constexpr int channel=0;
    static constexpr unsigned songs=26;
    std::array<nfsu::audio::Segment,songs> list{};
    ndspWaveBuf wave[buffers]{};
    // AudioGuard protects the live output gain and its deadline. Keep the
    // normal 8/10 PCM scaling exact, including samples queued before speech.
    static constexpr int normalVolume=8;
    u64 duckEnd=0;
    float gainLocked()const{return duckEnd?.63f*3.f/8.f:.63f;}
    void applyGainLocked(){
        const float gain=gainLocked();
        if(legacy&&started){
            for(unsigned i=0;i<2;++i){
                const u32 v=CSND_VOL(gain,i?1.f:-1.f);
                CSND_SetVol(channels[i],v,v);
            }
            csndExecCmds(true);
        }else if(initialized&&samples){
            float mix[12]={gain,gain};ndspChnSetMix(channel,mix);
        }
    }
    void duck(u64 until){
        AudioGuard lock;
        if(duckEnd==until)return;
        duckEnd=until;applyGainLocked();
    }
    void checkGain(){
        AudioGuard lock;
        if(duckEnd&&svcGetSystemTick()>=duckEnd){
            duckEnd=0;applyGainLocked();
        }
    }
    // One active music device at a time. Carry the last heard menu song
    // across player destruction and race dispatch without changing saves.
    inline static std::atomic<int> previousMenu{-1};
    bool heard=false;
    bool beginMenu(int& key){
        if(key<19||key!=previousMenu.exchange(-1))return true;
        const int nextKey=key==25?19:key+1;
        if(!requested.compare_exchange_strong(key,nextKey))return false;
        key=nextKey;
        return true;
    }
    std::atomic<int> requested{19},playing{-1},submitted{0};
    std::atomic<bool> quit{false};
    Thread worker=nullptr;
    bool systemAudio=false;
    unsigned char* samples=nullptr;
    bool initialized=false,priming=true;
    std::atomic<int> underruns{0};
    void checkpoint(int key){
        while(paused.load()&&!quit.load()&&requested.load()==key)svcSleepThread(3000000);
        checkGain();
        if(quit.load()||requested.load()!=key)throw Cancel{};
    }
    struct Cancel{};
    // Alternate output for homebrew environments without a DSP component.
    // Run a pair of looping PCM16 channels and feed them from the same decoder.
    bool legacy=false,started=false;
    int channels[2]={-1,-1};
    static constexpr unsigned ring=32768;
    std::atomic<bool> paused{false};
    u64 baseTick=0,written=0;
    unsigned interval=0;
    void stopRingLocked(){
        if(started){
            for(int ch:channels)CSND_SetPlayState(ch,0);
            csndExecCmds(true);
            started=false;
        }
        written=0;
    }
    void stopRing(){AudioGuard lock;stopRingLocked();}
    void beginRing(unsigned rate){
        interval=CSND_TIMER(rate);
        baseTick=svcGetSystemTick();
        started=true;
        for(int i=0;i<2;i++){
            auto data=samples+i*ring*2;
            if(csndPlaySound(channels[i],SOUND_REPEAT|SOUND_FORMAT_16BIT|SOUND_LINEAR_INTERP,rate,
                     gainLocked(),i?1.f:-1.f,data,data,ring*2)!=0)throw std::runtime_error("audio channel");
        }
    }
    u64 readHead()const{
        if(!started)return 0;
        return u64(double(svcGetSystemTick()-baseTick)*(double(0x3FEC3FC)/interval/double(SYSCLOCK_ARM11)));
    }
    void fillRing(const std::uint8_t* data,unsigned n,unsigned rate,int key){
        unsigned count=n/4;
        if(count>4096)throw std::runtime_error("PCM chunk");
        for(;;){
            checkpoint(key);
            {
                AudioGuard lock;
                if(paused.load())continue;
                u64 read=readHead();
                if(read&&written)heard=true;
                if(read>written){++underruns;stopRingLocked();read=0;}
                if(written+count<=read+ring-2048){
                    enqueue(data,count,rate);
                    return;
                }
                // HOME can leave less than one free block in the ring
                // with DMA stopped. Only the device can make space. Start
                // here on the producer, after the pause and cancel checks.
                if(!started)beginRing(rate);
            }
            svcSleepThread(4000000);
        }
    }
    void enqueue(const std::uint8_t* data,unsigned count,unsigned rate){
        const int volume=normalVolume;
        for(unsigned i=0;i<count;i++){
            unsigned offset=((written+i)&(ring-1))*2;
            s16 stereo[2];std::memcpy(stereo,data+4*i,4);
            for(int j=0;j<2;j++){s16 sample=int(stereo[j])*volume/10;std::memcpy(samples+offset+j*2*ring,&sample,2);}
        }
        for(int i=0;i<2;i++){
            auto buf=samples+2*i*ring;
            unsigned at=written&(ring-1),first=std::min(count,ring-at);
            GSPGPU_FlushDataCache(buf+2*at,2*first);
            if(first<count)GSPGPU_FlushDataCache(buf,2*(count-first));
        }
        written+=count;
        if(!started&&written>=16384)beginRing(rate);
        submitted.fetch_add(1);
    }
    // AudioGuard protects all ring state. After an underrun a short final
    // chunk needs explicit startup. Silence free space without advancing
    // the valid sample count, then poll without holding the audio lock.
    bool drainedLocked(unsigned rate,bool& padded){
        const u64 read=readHead();
        if(read>=written){stopRingLocked();return true;}
        if(!padded){
            const unsigned end=written&(ring-1);
            const unsigned n=ring-unsigned(std::min<u64>(ring,written-read));
            for(int j=0;j<2;j++){
                auto p=samples+2*j*ring;
                const unsigned run=std::min(n,ring-end);
                std::memset(p+2*end,0,2*run);
                if(run<n)std::memset(p,0,2*(n-run));
                GSPGPU_FlushDataCache(p,ring*2);
            }
            padded=true;
        }
        if(!started)beginRing(rate);
        return false;
    }
    void pause(bool p){
        AudioGuard lock;
        paused.store(p);
        if(legacy){
            if(!p||!written)return;
            // CSND has no pause cursor. Freeze the unplayed interval at
            // offset zero in both planes before relinquishing the lock.
            const u64 end=written,read=std::min(readHead(),end);
            if(read)heard=true;
            stopRingLocked();
            written=end-read;
            for(unsigned i=0;i<2;++i){
                auto* plane=samples+2*i*ring;
                std::rotate(plane,plane+2*(read%ring),plane+2*ring);
                std::memset(plane+2*written,0,2*(ring-written));
                GSPGPU_FlushDataCache(plane,2*ring);
            }
        }
        else if(initialized)ndspChnSetPaused(channel,p||priming);
    }

    static void run(void* p){static_cast<Player*>(p)->stream();}
    bool busy(unsigned slot){
        auto status=static_cast<volatile ndspWaveBuf&>(wave[slot]).status;
        return status==NDSP_WBUF_QUEUED||status==NDSP_WBUF_PLAYING;
    }
    void stream(){
      try {
        std::vector<char> cache(96*1024);
        std::ifstream file;
        file.rdbuf()->pubsetbuf(cache.data(),cache.size());
        file.open("sdmc:/3ds/SquareData/v2/music.ast",std::ios::binary);
        if(!file){playing=-2;return;}
        while(!quit.load()){
            int key=requested.load();
            // A short menu visit should not repeat the same opening
            // after every transition. Never skip an unplayed song.
            if(!beginMenu(key))continue;
            auto& track=list[key%songs];
            unsigned write=0,queued=0;
            auto guard=[&](){checkpoint(key);};
            try{
                guard();
                if(legacy)stopRing();
                else {
                    AudioGuard lock;
                    priming=true;
                    ndspChnSetPaused(channel,true);
                    ndspChnWaveBufClear(channel);
                    ndspChnSetRate(channel,float(track.rate));
                }
                {
                    AudioGuard lock;heard=false;
                }
                playing=key%songs;
                nfsu::audio::decode_ast_segment(file,track,[&](const std::uint8_t* data,size_t n){
                    guard();
                    if(legacy){fillRing(data,n,track.rate,key);return;}
                    while(busy(write)){svcSleepThread(3000000);guard();}
                    if(!n||n>bytes||n%4)throw std::runtime_error("stereo block");
                    if(!priming&&!write)heard=true; // first buffer has been reused
                    auto& w=wave[write];w={};
                    auto block=samples+write*bytes;
                    std::memcpy(block,data,n);
                    auto pcm=(s16*)block;int volume=normalVolume;
                    for(unsigned i=0;i<n/2;++i)pcm[i]=int(pcm[i])*volume/10;
                    DSP_FlushDataCache(block,n);
                    w.data_vaddr=block;w.nsamples=n/4;
                    {
                        AudioGuard lock;
                        if(!priming&&!busy((write+buffers-1)%buffers)){
                            heard=true;
                            ++underruns;priming=true;queued=0;
                            ndspChnSetPaused(channel,true);
                        }
                        ndspChnWaveBufAdd(channel,&w);
                        if(priming&&++queued>=5){
                            priming=false;ndspChnSetPaused(channel,paused.load());
                        }
                    }
                    submitted.fetch_add(1);
                    write=(write+1)%buffers;
                });
                if(legacy){
                    bool padded=false;
                    for(;;){
                        guard();
                        {
                            AudioGuard lock;
                            if(paused.load())continue;
                            if(drainedLocked(track.rate,padded))break;
                        }
                        svcSleepThread(3000000);
                    }
                }else {
                    {AudioGuard lock;priming=false;ndspChnSetPaused(channel,paused.load());}
                    for(unsigned i=0;i<buffers;i++)while(busy(i)){svcSleepThread(3000000);guard();}
                }
                // Advance through the 19 race tracks by default. A manual
                // skip can also select the seven menu tracks.
                int next=key==18?0:key==25?19:key+1;
                requested.compare_exchange_strong(key,next);
            }catch(const Cancel&){
                if(key>=19&&playing.load()==key){
                    AudioGuard lock;
                    if(legacy)heard=heard||(written&&readHead());
                    else if(!priming){
                        // Wave slots beyond the current submission can still
                        // contain DONE flags from the preceding song.
                        const auto state=static_cast<volatile ndspWaveBuf&>(wave[0]).status;
                        if(state==NDSP_WBUF_DONE||ndspChnGetSamplePos(channel))heard=true;
                    }
                    if(heard)previousMenu=key;
                }
                file.clear();
            }
        }
      }catch(...){playing=-2;}
      if(legacy)stopRing();
    }
    bool readPlaylist(const char* indexPath,const char* musicPath){
        // The 26 track boundaries refer to this edition's own AST.
        // Check the installed file before starting a decoder or audio device.
        std::ifstream music(musicPath,std::ios::binary|std::ios::ate);
        const std::streamoff length=music.tellg();
#ifdef NFSU_3DS_EDITION
        if(length!=152024576)return false;
#else
        if(length<=0||length>149157632)return false;
#endif
        std::ifstream index(indexPath,std::ios::binary);
        for(auto& s:list){
            std::uint32_t row[7];
            if(!index.read(reinterpret_cast<char*>(row),sizeof row)||row[0]>=row[1]||row[1]>length||
               !row[2]||row[4]!=2||row[3]<16000||row[3]>48000||!row[5])return false;
            s={row[0],row[1],row[2],row[3],row[4],row[5],nfsu::audio::Codec(row[6])};
        }
        return index.peek()==std::char_traits<char>::eof()&&!index.bad();
    }
    bool start(){
        LightLock_Init(&audioLock);
        if(!readPlaylist("sdmc:/3ds/SquareData/v2/trax.bin","sdmc:/3ds/SquareData/v2/music.ast"))return false;
        if(R_FAILED(ndspInit())){
            if(csndInit()!=0){playing=-3;return false;}
            int got=0;
            for(int i=0;i<32&&got<2;i++)if(csndChannels&(1u<<i))channels[got++]=i;
            if(got!=2){csndExit();playing=-4;return false;}
            legacy=true;
            samples=static_cast<unsigned char*>(linearAlloc(4*ring));
            if(samples)std::memset(samples,0,4*ring);
        }else{
        initialized=true;
        ndspSetOutputMode(NDSP_OUTPUT_STEREO);
        ndspChnReset(channel);
        ndspChnSetFormat(channel,NDSP_FORMAT_STEREO_PCM16);
        ndspChnSetInterp(channel,NDSP_INTERP_POLYPHASE);
        float mix[12]={.63f,.63f};ndspChnSetMix(channel,mix);
        samples=static_cast<unsigned char*>(linearAlloc(buffers*bytes));
        }
        if(!samples){stop();return false;}
        s32 pri=0x30;
        svcGetThreadPriority(&pri,CUR_THREAD_HANDLE);
        // Keep the decoder off the command producer when the loader allows
        // system-core time. Do not lower an existing, larger CPU allocation.
        auto priority=std::clamp<int>(pri-1,0x19,0x30);
        u32 share=0;
        if((R_SUCCEEDED(APT_GetAppCpuTimeLimit(&share))&&share>=30)||
           R_SUCCEEDED(APT_SetAppCpuTimeLimit(30))){
            worker=threadCreate(run,this,256*1024,priority,1,false);
            systemAudio=worker!=nullptr;
        }
        if(!worker)worker=threadCreate(run,this,256*1024,priority,-2,false);
        if(!worker){stop();return false;}
        return true;
    }
    void skip(int delta){requested=next(delta);}
    int next(int delta){int i=requested.load(),base=i<19?0:19,n=base?7:19;return base+(i-base+n+delta)%n;}
    void stop(){
        quit=true;
        if(worker){threadJoin(worker,U64_MAX);threadFree(worker);worker=nullptr;}
        if(legacy){csndExit();legacy=false;}
        if(initialized){ndspChnWaveBufClear(channel);ndspChnReset(channel);ndspExit();initialized=false;}
        if(samples){linearFree(samples);samples=nullptr;}
    }
};
}
