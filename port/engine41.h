#pragma once
#include "nfsu/audio.h"
#include "nfsu/m3_gtr.h"
#include "nfsu/race_audio_mix.h"
#include "nfsu/sha256.h"
namespace nfsu::audio::bmw41 {
struct RaceAudioSnapshot {
 float rpm,speed_mps,throttle;
 int gear;
 bool engine_cutoff;
};
constexpr std::uint32_t kOutputRate = 22050;
constexpr std::size_t kMixVoices = 131;

// PCM is interleaved signed 16-bit at its original rate. Loop end is exclusive.
struct PcmClip {
    std::vector<std::int16_t> pcm;
    std::uint32_t rate = 0;
    std::uint32_t channels = 0;
    std::uint32_t loop_start = 0;
    std::uint32_t loop_end = 0;
    std::size_t frames() const noexcept { return channels ? pcm.size() / channels : 0; }
    bool valid() const noexcept;
};

// Recovered652FD0/6533C0/6512F0 software stereo publication. Fresh127
// normal gain, master1, speaker angles90/270; not DirectSound/HRTF mixing.
std::array<float,2> stereo_pan_gains(std::uint16_t azimuth,
                                  std::uint32_t gain_q15) noexcept;

// The caller serializes control and render calls. No allocation, clock or I/O
// occurs in render; all arithmetic and voice order are fixed.
class Mixer {
public:
    bool play(std::size_t slot, const PcmClip* clip, bool loop,
              std::uint32_t gain_q15 = 32768, std::uint32_t pitch_q16 = 65536,
              bool fade_in = false) noexcept;
    void control(std::size_t slot, std::uint32_t gain_q15,
                 std::uint32_t pitch_q16) noexcept;
    // Native64D280 applies angular panning only to mono sources. Generic
    // UI/music playback retains its existing level until explicitly bound.
    void pan(std::size_t slot, std::uint16_t azimuth) noexcept;
    void stop(std::size_t slot) noexcept;
    void release(std::size_t slot) noexcept;
    bool active(std::size_t slot) const noexcept;
    std::uint64_t clipped_samples() const noexcept { return clipped_samples_; }
    // Opt-in stereo-linked peak limiter. Instant attack, linear 50 ms release.
    // A port output policy, not a recovered retail mastering curve. Raw overflow
    // remains observable independently of final PCM saturation.
    void set_peak_limiter(bool enabled) noexcept;
    std::uint64_t overloaded_samples() const noexcept { return overloaded_samples_; }
    std::uint64_t limited_frames() const noexcept { return limited_frames_; }
    // Optional streamed voice is summed before the final clamp.
    void render(std::int16_t* stereo, std::size_t frames,
                const std::int16_t* stream = nullptr,
                std::uint32_t stream_gain_q15 = 0,
                std::uint32_t effects_gain_q15 = 32768) noexcept;
private:
    struct Voice {
        const PcmClip* clip = nullptr;
        std::uint64_t phase_q32 = 0;
        std::uint32_t gain_q15 = 0;
        std::uint32_t target_gain_q15 = 0;
        std::uint32_t ramp_origin_q15 = 0;
        std::uint32_t ramp_left = 0;
        std::uint32_t pitch_q16 = 65536;
        bool loop = false;
        bool angular_pan = false;
        std::uint16_t azimuth = 0;
        std::uint32_t pan_gain = UINT32_MAX;
        std::array<float,2> channel_gains{};
    };
    std::array<Voice, kMixVoices> voices_{};
    std::uint64_t clipped_samples_ = 0;
    std::uint64_t overloaded_samples_ = 0, limited_frames_ = 0;
    std::uint64_t limiter_gain_q32_ = 1ULL << 32;
    bool peak_limiter_ = false;
};

namespace {

std::int16_t sample_at(const PcmClip& clip, std::size_t frame,
                       std::uint32_t channel) noexcept {
    return clip.pcm[frame * clip.channels +
                    (clip.channels == 1 ? 0 : channel)];
}

std::int32_t interpolate(std::int32_t first, std::int32_t second,
                         std::uint64_t numerator,
                         std::uint64_t denominator) noexcept {
    return first + static_cast<std::int32_t>(
        (static_cast<std::int64_t>(second - first) *
         static_cast<std::int64_t>(numerator)) /
        static_cast<std::int64_t>(denominator));
}

// The AST source interval contains the output time. The largest
// possible product is 65535 * 48000, which fits unsigned but not signed
// 32 bits. Restore the sign after division to retain truncation toward
// zero without two software 64-bit divisions per stereo frame on ARM.
std::int16_t stream_sample(std::int16_t first, std::int16_t second,
                           std::uint32_t fraction) noexcept {
    static_assert(kOutputRate <= UINT32_MAX / 65535U);
    const int delta = int(second) - int(first);
    const auto magnitude = static_cast<std::uint32_t>(delta < 0 ? -delta : delta);
    const int shift = static_cast<int>(magnitude * fraction / kOutputRate);
    return static_cast<std::int16_t>(delta < 0 ? first - shift : first + shift);
}

constexpr std::uint32_t kGainRampFrames = 240;

// Original256-bin speaker table, generated once before audio callbacks.
// Quantize through integer bytes, including positive zero at the cardinals.
const std::array<std::array<float,2>,256> stereo_pan_table=[] {
    std::array<std::array<float,2>,256> table{};
    constexpr float rad=0.017453294F,half_pi=1.5707964F;
    const float first=90.F*rad,last=270.F*rad,wrap=-90.F*rad;
    for(unsigned i=0;i<table.size();++i) {
        const float deg=float(i)*1.40625F;
        const float phase=deg<90.F?((deg*rad-wrap)/(first-wrap))*half_pi:
            deg<270.F?((deg*rad-last)/(first-last))*half_pi:
            (((360.F-deg)*-1.F*rad-wrap)/(first-wrap))*half_pi;
        table[i]={float(int(std::nearbyint(std::sin(phase)*255.F)))*(1.F/255.F),
                  float(int(std::nearbyint(std::cos(phase)*255.F)))*(1.F/255.F)};
    }
    return table;
}();

std::int16_t clamp16(std::int64_t value) noexcept {
    return static_cast<std::int16_t>(std::max<std::int64_t>(-32768,
        std::min<std::int64_t>(32767, value)));
}

std::int16_t le16(const std::uint8_t* data) noexcept {
    return static_cast<std::int16_t>(static_cast<std::uint16_t>(data[0]) |
        (static_cast<std::uint16_t>(data[1]) << 8));
}

struct StreamStopped {};
struct StreamRedirect {};

} // namespace

std::array<float,2> stereo_pan_gains(std::uint16_t azimuth,
                                   std::uint32_t gain_q15) noexcept {
    const float volume=float(std::min<std::uint32_t>(gain_q15,32767U))*(1.F/32767.F);
    // Keep6512F0's float products: cancelling127 changes rounded results.
    const float scalar=(127.F*volume)*(1.F/127.F);
    const auto& coefficient=stereo_pan_table[azimuth>>8];
    return {scalar*coefficient[0],scalar*coefficient[1]};
}

bool PcmClip::valid() const noexcept {
    if (rate < 8000 || rate > 192000 || (channels != 1 && channels != 2) ||
        pcm.empty() || pcm.size() % channels || frames() > 100000000)
        return false;
    return !loop_end || (loop_end <= frames() && loop_start < loop_end);
}

bool Mixer::play(std::size_t slot, const PcmClip* clip, bool loop,
                 std::uint32_t gain_q15, std::uint32_t pitch_q16,
                 bool fade_in) noexcept {
    if (slot >= voices_.size() || !clip || !clip->valid() || !pitch_q16)
        return false;
    const auto gain = std::min<std::uint32_t>(gain_q15, 32768U);
    voices_[slot] = {clip, 0, fade_in ? 0U : gain, gain,
                     fade_in ? 0U : gain, fade_in ? kGainRampFrames : 0U,
                     std::min<std::uint32_t>(pitch_q16, 262144U), loop};
    return true;
}

void Mixer::control(std::size_t slot, std::uint32_t gain_q15,
                    std::uint32_t pitch_q16) noexcept {
    if (slot >= voices_.size()) return;
    auto& voice = voices_[slot];
    const auto gain = std::min<std::uint32_t>(gain_q15, 32768U);
    if (gain != voice.target_gain_q15) {
        voice.ramp_origin_q15 = voice.gain_q15;
        voice.target_gain_q15 = gain;
        voice.ramp_left = kGainRampFrames;
    }
    voice.pitch_q16 = std::max<std::uint32_t>(1U, std::min<std::uint32_t>(pitch_q16, 262144U));
}

void Mixer::pan(std::size_t slot,std::uint16_t azimuth) noexcept {
    if(slot>=voices_.size())return;
    auto& voice=voices_[slot];
    if(!voice.clip||voice.clip->channels!=1)return;
    if(!voice.angular_pan||voice.azimuth!=azimuth)voice.pan_gain=UINT32_MAX;
    voice.angular_pan=true;voice.azimuth=azimuth;
}

void Mixer::stop(std::size_t slot) noexcept {
    if (slot < voices_.size()) voices_[slot] = {};
}

void Mixer::release(std::size_t slot) noexcept {
    if (slot < voices_.size()) voices_[slot].loop = false;
}

bool Mixer::active(std::size_t slot) const noexcept {
    return slot < voices_.size() && voices_[slot].clip;
}

void Mixer::set_peak_limiter(bool enabled) noexcept {
    peak_limiter_ = enabled;
    limiter_gain_q32_ = 1ULL << 32;
}

void Mixer::render(std::int16_t* stereo, std::size_t frames,
                   const std::int16_t* stream,
                   std::uint32_t stream_gain_q15,
                   std::uint32_t effects_gain_q15) noexcept {
    if (!stereo) return;
    // Per block, walk each voice over consecutive samples. Loop bounds
    // and the resampling step stay out of the inner loop. Keep the same
    // voice order per sample and delay limiting until all voices finish.
    constexpr std::size_t tile=128;
    static_assert(kMixVoices<65535,"signed sample accumulator");
    std::array<std::uint64_t,kMixVoices> steps;
    std::array<std::size_t,kMixVoices> active;
    std::size_t sources=0;
    for (std::size_t i=0;i<voices_.size();++i) {
        const auto& voice=voices_[i];
        if (!voice.clip) continue;
        active[sources++]=i;
        steps[i]=std::max<std::uint64_t>(1,
            (static_cast<std::uint64_t>(voice.clip->rate)*voice.pitch_q16*65536ULL)/kOutputRate);
    }
    // Samples stay between signed 16-bit endpoints. Q15 gains are at
    // most 32768. Both a product and the sum of scaled voices fit i32.
    const auto gain=static_cast<std::int32_t>(std::min<std::uint32_t>(stream_gain_q15,32768U));
    for (std::size_t first=0;first<frames;) {
        const auto count=std::min(tile,frames-first);
        std::int32_t mix[tile][2]{};
        for (std::size_t at=0;at<sources;++at) {
            const auto slot=active[at];
            auto& voice=voices_[slot];
            if (!voice.clip) continue;
            const auto& clip=*voice.clip;
            // Valid clips have 1 or 2 channels and at most 100 million
            // frames. Avoid a software divider in this loop on ARMv7.
            const auto length=static_cast<std::uint32_t>(clip.pcm.size()>>(clip.channels-1));
            const auto loop_start=clip.loop_end?clip.loop_start:0;
            const auto loop_end=clip.loop_end?clip.loop_end:length;
#ifdef NFSU_VITA_MIX_TILE
            // For a constant gain and a contiguous interior span, decide the
            // channel layout, panning and loop boundary only once. Clip and
            // pitch limits bound the phase to 100M frames plus 128 * 16.
            // Leave the final interpolation pair, wraps and ramps to the
            // scalar path so it alone publishes stop and loop transitions.
            const auto stride=steps[slot];
            const auto end=voice.loop?loop_end:length;
            auto phase=voice.phase_q32;
            if(!voice.ramp_left&&((phase+stride*(count-1))>>32)+1<end) {
                const auto* samples=clip.pcm.data();
                const auto level=std::int32_t(voice.gain_q15);
                const auto mono=[&](std::uint64_t cursor) {
                    const auto* s=samples+std::uint32_t(cursor>>32);
                    return interpolate(s[0],s[1],std::uint32_t(cursor),1ULL<<32);
                };
                if(voice.angular_pan&&voice.pan_gain!=voice.gain_q15) {
                    voice.channel_gains=stereo_pan_gains(voice.azimuth,voice.gain_q15);
                    voice.pan_gain=voice.gain_q15;
                }
                if(!level)phase+=stride*count;
                else if(voice.angular_pan) {
                    // pan() only binds a mono voice.
                    const auto gains=voice.channel_gains;
                    for(std::size_t j=0;j<count;++j,phase+=stride) {
                        const auto x=float(mono(phase));
                        mix[j][0]+=std::int32_t(x*gains[0]);
                        mix[j][1]+=std::int32_t(x*gains[1]);
                    }
                } else if(clip.channels==1) {
                    for(std::size_t j=0;j<count;++j,phase+=stride) {
                        const auto x=mono(phase)*level/32768;
                        mix[j][0]+=x;
                        mix[j][1]+=x;
                    }
                } else {
                    for(std::size_t j=0;j<count;++j,phase+=stride) {
                        const auto* s=samples+2*std::uint32_t(phase>>32);
                        const auto f=std::uint32_t(phase);
                        mix[j][0]+=interpolate(s[0],s[2],f,1ULL<<32)*level/32768;
                        mix[j][1]+=interpolate(s[1],s[3],f,1ULL<<32)*level/32768;
                    }
                }
                voice.phase_q32=phase;
                continue;
            }
#endif
            for(std::size_t j=0;j<count;++j) {
                auto index=static_cast<std::uint32_t>(voice.phase_q32 >> 32);
                if (voice.loop && index>=loop_end) {
                    // Integral loop points leave the fractional part unchanged.
                    index=loop_start+(index-loop_end)%(loop_end-loop_start);
                    voice.phase_q32=(std::uint64_t(index)<<32) | std::uint32_t(voice.phase_q32);
                }
                if (index>=length) { voice={}; break; }
                if (voice.ramp_left) {
                    const auto elapsed = kGainRampFrames - voice.ramp_left + 1;
                    const auto delta = static_cast<std::int32_t>(voice.target_gain_q15) -
                                       static_cast<std::int32_t>(voice.ramp_origin_q15);
                    voice.gain_q15 = static_cast<std::uint32_t>(
                        static_cast<std::int32_t>(voice.ramp_origin_q15) +
                        delta * static_cast<std::int32_t>(elapsed) /
                        static_cast<std::int32_t>(kGainRampFrames));
                    --voice.ramp_left;
                }
                auto next=index+1;
                if (voice.loop && next>=loop_end) next=loop_start;
                else if (next>=length) next=index;
                const auto fraction = voice.phase_q32 & 0xFFFFFFFFULL;
                const auto sample_left = interpolate(sample_at(clip, index, 0),
                    sample_at(clip, next, 0), fraction, 1ULL << 32);
                const auto sample_right = clip.channels==1 ? sample_left :
                    interpolate(sample_at(clip, index, 1),
                    sample_at(clip, next, 1), fraction, 1ULL << 32);
                if(voice.angular_pan) {
                    if(voice.pan_gain!=voice.gain_q15) {
                        voice.channel_gains=stereo_pan_gains(voice.azimuth,voice.gain_q15);
                        voice.pan_gain=voice.gain_q15;
                    }
                    // Portable PCM accumulator/resampler remains a backend boundary.
                    mix[j][0]+=static_cast<std::int32_t>(float(sample_left)*voice.channel_gains[0]);
                    mix[j][1]+=static_cast<std::int32_t>(float(sample_right)*voice.channel_gains[1]);
                }else {
                    const auto level=static_cast<std::int32_t>(voice.gain_q15);
                    mix[j][0] += sample_left * level / 32768;
                    mix[j][1] += sample_right * level / 32768;
                }
                voice.phase_q32+=steps[slot];
            }
        }
        for(std::size_t j=0;j<count;++j) {
            const auto frame=first+j;
            // Scale the wide effects sum before adding the stream. The
            // stereo limiter must see the complete mix at every slider value.
            const auto channel=[&](unsigned c){
                auto v=mix[j][c];
                if(effects_gain_q15<32768)
                    v=std::int32_t(std::int64_t(v)*effects_gain_q15/32768);
                if(stream)v+=stream[frame*2+c]*gain/32768;
                return v;
            };
            const std::int32_t left=channel(0),right=channel(1);
            // The bounded accumulator cannot be INT_MIN. The limiter
            // uses a symmetric peak even though -32768 fits in PCM.
            constexpr std::uint64_t unity = 1ULL << 32;
            const auto peak = static_cast<std::uint32_t>(
                std::max(std::abs(left), std::abs(right)));
            if (peak <= 32767 && limiter_gain_q32_ == unity) {
                stereo[frame*2] = static_cast<std::int16_t>(left);
                stereo[frame*2+1] = static_cast<std::int16_t>(right);
                continue;
            }
            const unsigned over = unsigned(left < -32768 || left > 32767) +
                                  unsigned(right < -32768 || right > 32767);
            overloaded_samples_ += over;
            if (peak_limiter_) {
                constexpr std::uint64_t release = unity / (kOutputRate / 20);
                const auto target = peak > 32767 ? (32767ULL * unity) / peak : unity;
                limiter_gain_q32_ = std::min<std::uint64_t>(target, limiter_gain_q32_ + release);
                limited_frames_ += limiter_gain_q32_ < unity;
                // target rounds down, so neither output can exceed 32767
                // in magnitude. No second clamp or clip counter update.
                const auto level = static_cast<std::int64_t>(limiter_gain_q32_);
                stereo[frame*2] = static_cast<std::int16_t>(left * level / std::int64_t(unity));
                stereo[frame*2+1] = static_cast<std::int16_t>(right * level / std::int64_t(unity));
            } else {
                clipped_samples_ += over;
                stereo[frame*2] = clamp16(left);
                stereo[frame*2+1] = clamp16(right);
            }
        }
        first+=count;
    }
}

double finite_clamp(double value, double low, double high) noexcept {
    if (!std::isfinite(value)) return low;
    return std::max(low, std::min(high, value));
}

PcmClip decode_clip(const std::vector<std::uint8_t>& bytes,
                    const Bank& bank, std::uint32_t index) {
    const auto found = std::find_if(bank.samples.begin(), bank.samples.end(),
        [&](const Sample& sample) { return sample.index == index; });
    if (found == bank.samples.end()) throw std::runtime_error("sample index absent");
    PcmClip clip;
    clip.rate = found->rate;
    clip.channels = found->channels;
    clip.loop_start = found->loop_start;
    clip.loop_end = found->loop_end;
    clip.pcm.reserve(static_cast<std::size_t>(found->frames) * found->channels);
    decode_bank_sample(bytes, *found, [&](const std::uint8_t* pcm, std::size_t size) {
        if (size % 2) throw std::runtime_error("odd PCM byte count");
        for (std::size_t i = 0; i < size; i += 2)
            clip.pcm.push_back(static_cast<std::int16_t>(
                static_cast<std::uint16_t>(pcm[i]) |
                (static_cast<std::uint16_t>(pcm[i + 1]) << 8)));
    });
    if (!clip.valid() || clip.frames() != found->frames)
        throw std::runtime_error("invalid decoded clip");
    return clip;
}

// Included inside nfsu::audio. MW pvehicle/bmwm3gtre46 points at
// engineaudio/tvr_cerb. All decoding and cycle preparation are load-time.
// Two neighboring, pitch-matched RPM bands crossfade on each GIN layer.
// The UG engine voices are joined by the available human effect slots
// for the fuel cut loop and the two CAR_Sputter players.
struct M3EngineAudio {
    struct Sweep {
        float low=0,high=0;
        std::array<PcmClip,51> bands;
        std::array<float,51> rpm{};

        void decode(const std::vector<std::uint8_t>& b) {
            auto word=[&](std::size_t off) {
                return std::uint32_t(b.at(off))|(std::uint32_t(b.at(off+1))<<8)|
                    (std::uint32_t(b.at(off+2))<<16)|(std::uint32_t(b.at(off+3))<<24);
            };
            const auto cycles=word(20),samples=word(24),rate=word(28);
            const auto first=236+4*(cycles+1);
            if(word(0)!=0x75736e47||word(4)!=0x3032||word(16)!=50||rate!=24000||
               cycles<5||cycles>300||samples>200000||b.size()!=first+19*((samples+31)/32))
                throw std::runtime_error("unsupported Ginsu sweep");
            std::memcpy(&low,b.data()+8,4);std::memcpy(&high,b.data()+12,4);
            // EA-XAS v0. Each block stores two signed 12-bit histories
            // followed by 30 high-nibble-first ADPCM differences.
            std::vector<std::int16_t> pcm;
            pcm.reserve(samples+31);
            for(std::size_t pos=first;pos<b.size();pos+=19) {
                const auto header=word(pos);
                const unsigned mode=header&15,shift=(header>>16)&15;
                constexpr int a[]={0,240,460,392},c[]={0,0,-208,-220};
                if(mode>3)throw std::runtime_error("invalid Ginsu predictor");
                int previous=std::int16_t(header&65520),last=std::int16_t((header>>16)&65520);
                pcm.push_back(std::int16_t(previous));pcm.push_back(std::int16_t(last));
                for(unsigned i=0;i<30;++i) {
                    const unsigned bits=(b[pos+4+i/2]>>((i&1)?0:4))&15;
                    const int delta=std::int16_t(bits<<12)>>shift;
                    const int next=std::clamp((delta*256+a[mode]*last+c[mode]*previous)/256,-32768,32767);
                    pcm.push_back(std::int16_t(next));previous=last;last=next;
                }
            }
            // The RPM map descends for engine braking. Both sets of grain
            // boundaries advance in sample order. Keep three whole cycles,
            // blending the fourth into the first across the loop seam.
            std::vector<std::uint32_t> marks;
            for(unsigned i=0;i<=cycles;++i) {
                const auto at=word(236+4*i);
                if(at>=samples||(i&&at<=marks.back()))throw std::runtime_error("invalid Ginsu cycle");
                marks.push_back(at);
            }
            for(unsigned j=0;j<bands.size();++j) {
                const auto sample=word(32+j*4);
                const int at=int(std::lower_bound(marks.begin(),marks.end(),sample)-marks.begin());
                const auto index=unsigned(std::clamp(at-2,0,int(cycles)-4));
                const auto start=marks[index],end=marks[index+3];
                const auto n=marks[index+1]-start,m=marks[index+4]-end;
                auto& clip=bands[j];
                clip.rate=rate;clip.channels=1;clip.loop_end=end-start;
                clip.pcm.assign(pcm.begin()+start,pcm.begin()+end);
                for(unsigned i=0;i<n;++i) {
                    const float u=float(i)/float(n);
                    const auto tail=pcm[end+std::min<unsigned>(unsigned(u*float(m)),m-1)];
                    clip.pcm[i]=std::int16_t(u*float(clip.pcm[i])+(1.F-u)*float(tail));
                }
                rpm[j]=360.F*float(rate)/float(end-start);
            }
        }
    };
    Sweep power,coast;
    std::array<PcmClip,8> loops;
    PcmClip whine;
    std::array<PcmClip,12> sweets;
    std::array<const PcmClip*,8> playing{};
    static constexpr unsigned limiter=95,crackle=96,sputter=97;
    int gear=0;
    unsigned releases=0;
    bool loaded_pedal=false;
    float throttle=0,cut=0;

    // The two donor packs share Ginsu sweeps. The PS2 pack keeps its
    // original engine bank and expands the two SPU banks to PCM at build time.
    struct Layout {
        std::size_t engine, whine, effects;
        const char* digest;
        constexpr std::size_t bytes() const {return engine+97472+40045+whine+effects;}
    };
    static constexpr Layout pc{111960,21236,35168,
        "E5F297A36BB368DDAC11FB2A3F3933459E595C64F09AEC0DAE5E6C659CDE861C"};
    static constexpr Layout ps2{112984,52980,111072,
        "7EE6868ADAC986D20FCA6B7E8541DC4AC7D79D29269EE4CADC9E88E915A36E4B"};

    static std::shared_ptr<M3EngineAudio> try_load(const std::filesystem::path& root) noexcept {
        try {
            std::ifstream f(root/"Addons"/"M3GTR.audio.bin",std::ios::binary|std::ios::ate);
            static_assert(pc.bytes()==kM3AudioBytes);
            const std::streamoff length=f.tellg();
            const auto& layout=length==std::streamoff(ps2.bytes())?ps2:pc;
            if(!f||length!=std::streamoff(layout.bytes()))return {};
            f.seekg(0);
            auto result=std::make_shared<M3EngineAudio>();
            result->load(f,layout);
            return result;
        }catch(const std::exception&){
            // Never publish partially decoded voices. The caller will load
            // the normal UG banks even if a local conversion is damaged.
            return {};
        }
    }

    void load(std::ifstream& f,const Layout& layout) {
        std::vector<std::uint8_t> audio(layout.bytes());
        if(!f.read(reinterpret_cast<char*>(audio.data()),std::streamsize(audio.size()))||
           sha256_hex(sha256(audio.data(),audio.size()))!=layout.digest)
            throw std::runtime_error("invalid M3 engine audio");
        auto next=audio.cbegin();
        const auto take=[&](std::size_t size) {
            if(size>std::size_t(audio.cend()-next))throw std::runtime_error("short M3 audio");
            const auto pos=next;next+=std::ptrdiff_t(size);
            return std::vector<std::uint8_t>(pos,next);
        };
        auto b=take(layout.engine);auto bank=parse_abk(b);
        for(unsigned i=0;i<loops.size();++i)loops[i]=decode_clip(b,bank,i+1);
        power.decode(take(97472));coast.decode(take(40045));
        b=take(layout.whine);whine=decode_clip(b,parse_abk(b),1);
        b=take(layout.effects);bank=parse_abk(b);
        // SWTN_CAR_66_MB has two modules. CAR_SWTN uses shift
        // selectors 0/1. CAR_Sputter has two players sharing table 0x958.
        for(unsigned i=0;i<sweets.size();++i)sweets[i]=decode_clip(b,bank,i+1);
    }

    std::size_t resident_bytes() const noexcept {
        std::size_t size=sizeof(*this);
        for(const auto* s:{&power,&coast})for(const auto& clip:s->bands)size+=2*clip.pcm.capacity();
        for(const auto& clip:loops)size+=2*clip.pcm.capacity();
        size+=2*whine.pcm.capacity();
        for(const auto& clip:sweets)size+=2*clip.pcm.capacity();
        return size;
    }

    void reset(Mixer& mixer) noexcept {
        for(auto slot:{limiter,crackle,sputter})mixer.stop(slot);
        playing.fill(nullptr);gear=0;throttle=0;cut=0;releases=0;loaded_pedal=false;
    }

    static float sputter_level(float rpm) noexcept {
        // Original CAR_Sputter gain curve at 0xb20, input 0..10000 RPM.
        constexpr float levels[]={0,0,0,0,0,0,939,2351,4016,5638,7536,9420,
            11441,13612,15914,18166,20316,22452,24372,26015,27408,28633,
            29650,30470,31236,31695,32155,32461,32767,32920};
        const float index=std::clamp(rpm,0.F,10000.F)*29.F/10000.F;
        const unsigned i=std::min(28U,unsigned(index));
        return std::min(1.F,(levels[i]+(index-float(i))*(levels[i+1]-levels[i]))/32767.F);
    }

    void update(const RaceAudioSnapshot& input,Mixer& mixer,int category,int shift_category,std::uint16_t pan) {
        const float rpm=float(finite_clamp(input.rpm,800,9500));
        const float speed=float(finite_clamp(std::abs(input.speed_mps),0,150));
        const float request=float(finite_clamp(input.throttle,0,1));
        throttle+=std::clamp(request-throttle,-.10F,.25F);
        // The pedal can stay fully pressed through every fuel cut on the
        // grid. Use the engine state, including the neutral gear cutoff,
        // without driving the overrun trigger from the limiter pulses.
        cut=input.engine_cutoff?1.F:std::max(0.F,cut-.5F);
        const float drive=throttle*(1.F-.70F*cut);
        const float release=1.F-throttle;
        const auto gain=[](float level,int volume) {
            return RaceAudioMix::engine_output(unsigned(std::clamp(level,0.F,32767.F)*29204.F/32768.F),volume);
        };
        // Match the UG engine bus on the same idle and full-load RPM trace.
        // Only the local V8 needs a level lift above idle.
        const float trim=.85F+1.55F*std::clamp((rpm-850.F)/2500.F,0.F,1.F);
        const auto voice=[&](unsigned i,const PcmClip& clip,float pitch,float volume) {
            const unsigned slot=i==7?limiter:(i<4?i:i+8);
            const auto p=unsigned(std::clamp(pitch,.25F,4.F)*65536.F);
            const auto g=unsigned(std::min(32767.F,trim*float(gain(volume,category))));
            if(playing[i]!=&clip||!mixer.active(slot)) {
                if(!mixer.play(slot,&clip,true,g,p,true))throw std::runtime_error("M3 engine voice unavailable");
                playing[i]=&clip;
            }else mixer.control(slot,g,p);
            mixer.pan(slot,pan);
        };
        const auto ramp=[](float x){return std::clamp(x,0.F,1.F);};
        const auto sweep=[&](const Sweep& s,unsigned base,float volume) {
            const float index=50*ramp((rpm-s.low)/(s.high-s.low));
            const auto left=std::min(unsigned(index),49U);
            for(unsigned j=left;j<=left+1;++j) {
                const float mix=std::sqrt(ramp(1.F-std::abs(index-float(j))));
                voice(base+(j&1),s.bands[j],rpm/s.rpm[j],mix*volume);
            }
        };
        // Use the original source levels, with UG master, camera and
        // category controls. Blend to the sweeps above their lower limits.
        const float accel=ramp((rpm-1500.F)/1300.F),decel=ramp((rpm-2079.F)/1300.F);
        sweep(power,0,25500*drive*accel);
        sweep(coast,2,20000*release*decel);
        // Denominators used by the bank pitch nodes at 0x2038..0x22c8.
        constexpr float keys[]={1500,2880,3360,6240};
        const unsigned low=rpm<keys[1]?0U:rpm<keys[2]?1U:2U;
        const float t=ramp((rpm-keys[low])/(keys[low+1]-keys[low]));
        const bool lifting=throttle<.5F;
        const float level=24500*drive*(1-.5F*accel)+18000*release*(1-.8F*decel);
        for(unsigned j=low;j<=low+1;++j) {
            const unsigned id=lifting&&j?j+3:j;
            const float source=id==6?6540.F:keys[j];
            voice(4+(j&1),loops[id],rpm/source,std::sqrt(j==low?1-t:t)*level);
        }
        // CAR_WHINE_00 is a loop, not a continuous tone at standstill.
        voice(6,whine,rpm/3200.F,17000*ramp(speed/12.F)*(.55F+.45F*drive));
        if(cut>0.F)voice(7,loops[7],rpm/6540.F,18000.F*cut);
        else if(playing[7]) {
            // Let the gain ramp finish before freeing the looping voice.
            mixer.control(limiter,0,unsigned(rpm/6540.F*65536.F));
            playing[7]=nullptr;
        }else if(mixer.active(limiter))mixer.stop(limiter);
        const auto play=[&](unsigned slot,unsigned index,float level,int bus) {
            mixer.play(slot,&sweets[index],false,gain(level,bus),65536,true);
            mixer.pan(slot,pan);
        };
        // MW 4EC5C1 and 4EC794 select 0/1 for the shift sweeteners.
        if(gear>=2&&input.gear>=2&&gear!=input.gear)
            play(15,input.gear>gear?1U:0U,25000,shift_category);
        // MW 4ED3E6..4ED453 passes RPM, pedal and Vol_Sputters to the
        // shared bank. Adapt a lift edge to the two original player groups.
        // Alternate the 20/21 table entries (samples 11/12) and vary the
        // short transient locally, leaving the race random streams alone.
        if(request>.5F)loaded_pedal=true;
        if(loaded_pedal&&request<.29F) {
            loaded_pedal=false;
            const float volume=32000.F*sputter_level(rpm);
            if(volume>0.F&&!input.engine_cutoff) {
                play(sputter,10+(releases&1U),volume,category);
                constexpr unsigned hits[]={6,3,7,4,8,5};
                play(crackle,hits[releases%6],volume*.55F,category);
                ++releases;
            }
        }
        gear=input.gear;
    }
};

}
