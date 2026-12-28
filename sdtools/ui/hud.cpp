// Serialize the HUD7 fields in handheld::Stream order. Strings and lists
// have u32 lengths. Host pointers and std::vector storage never cross over.
#include "nfsu/m3_handling.h"
#include "nfsu/race_hud.h"
#include "nfsu/race_setup.h"
#include <fstream>
#include <stdexcept>
#include <type_traits>

namespace {
using namespace std;
using namespace nfsu;
static_assert(sizeof(unsigned)==4 && sizeof(float)==4 && sizeof(bool)==1);
static_assert(sizeof(RaceHudTextGlyph)==28);

class Writer {
    ofstream out;
    template<class T> void put(const T& t) {
        static_assert(is_trivially_copyable_v<T>);
        out.write(reinterpret_cast<const char*>(&t),sizeof t);
    }
    void put(const string& s) {
        if (s.size()>4096) throw runtime_error("HUD string too long");
        put(unsigned(s.size()));
        out.write(s.data(),s.size());
    }
    template<class... T> void fields(const T&... values) { (put(values),...); }
    void object(const RaceDragHudObject& o) {
        fields(o.name,o.text,o.type,o.font,o.justification,o.transform,o.parent_transform,
               o.position,o.pivot,o.depth,o.width,o.height,o.uv,o.texture,o.color);
    }
    template<class T> void count(const vector<T>& list, unsigned limit=512) {
        if (list.size()>limit) throw runtime_error("HUD list too long");
        put(unsigned(list.size()));
    }
    void animations(const vector<DriftHudAnimation>& list) {
        count(list);
        for (const auto& a : list) {
            fields(a.object,a.state,a.duration,a.return_to_init);
            count(a.channels,64);
            for (const auto& c : a.channels) {
                fields(c.kind,c.target,c.duration,c.loop,c.base);
                count(c.keys);
                for (const auto& k : c.keys) fields(k.tick,k.value);
            }
        }
    }
    void common(const RaceHudAtlas& a) {
        // Explicit zero padding matches the 72-byte ARM minimap layout.
        const auto& m = a.map;
        fields(unsigned(m.valid),m.hash,m.track,m.width,m.height,0u,
               m.info_offset,m.payload_offset,m.payload_bytes,m.alpha_test,m.alpha_blend,
               uint16_t(0),m.offset_x,m.offset_y,m.world_span,m.rotation,m.start_angle,
               m.finish_angle,uint16_t(0),0u,a.lap_fonts,a.lap_font_heights,a.finish_kerning);
    }
    void texture(const RaceHudAtlas& a, unsigned offset, unsigned width, unsigned height) {
        auto morton = [](unsigned i){return (i&1)|((i&2)<<1)|((i&4)<<2);};
        constexpr unsigned stride = kRaceHudAtlasWidth;
        if (a.rgba.size() < 4*(offset+(height-1)*stride+width))
            throw runtime_error("HUD atlas truncated");
        vector<uint16_t> pixels(width*height);
        for (unsigned y=0; y<height; ++y) for (unsigned x=0; x<width; ++x) {
            auto p = &a.rgba[4*(offset+y*stride+x)];
            auto j = ((y/8)*(width/8)+x/8)*64+2*morton(y)+morton(x);
            pixels[j] = (p[0]>>4)*4096+(p[1]>>4)*256+(p[2]>>4)*16+(p[3]>>4);
        }
        out.write(reinterpret_cast<const char*>(pixels.data()),pixels.size()*2);
    }
public:
    explicit Writer(const string& path) : out(path,ios::binary) {
        out.exceptions(ios::failbit | ios::badbit);
    }
    void road(const RaceHudAtlas& a) {
        if (!a.boost_ready || !a.map.valid || a.height!=512)
            throw runtime_error("Incomplete road atlas");
        common(a);
        fields(a.countdown.position,a.countdown.color);
        texture(a,0,1024,512);
        texture(a,1537,256,256);
        put(0x424f4f53u);
        out.close();
    }
    void mode(const RaceHudAtlas& a, bool drag) {
        if (a.height!=(drag ? 1024u : 512u) ||
            (drag ? a.drag_objects.empty() : !a.drift_ready || a.drift_animations.empty()))
            throw runtime_error("Incomplete drag or drift atlas");
        fields(0x37445548u,a.height);
        common(a);
        fields(a.countdown_ready,a.boost_ready,a.lap_ready,a.drift_ready);
        object(a.countdown);
        object(a.drift_comment);
        animations(a.drift_animations);
        animations(a.drag_animations);
        put(a.drag_rpm_angles);
        count(a.drag_objects);
        for (const auto& o : a.drag_objects) object(o);
        for (const auto& s : a.drag_shift_labels) put(s);
        for (const auto& s : a.drag_failure_labels) put(s);
        for (const auto& s : a.drag_finish_places) put(s);
        put(a.drag_finish_time);
        texture(a,0,1024,a.height);
        if (!drag) texture(a,1537,256,256);
        out.close();
    }
};
} // namespace

void export_hud(const std::filesystem::path& root) {
    using namespace nfsu;
    using namespace std;
    string error;
    RaceHudAtlas atlas;
    if (!load_race_hud_atlas(root,atlas,error,true,true,false,1003)) throw runtime_error(error);
    Writer("romfs/hud.dat").road(atlas);
    for (unsigned i=1; i<=8; ++i) {
        if (!load_race_hud_atlas(root,atlas,error,false,false,true,1300+i))
            throw runtime_error(error);
        Writer("romfs/hud-drift"+(i==1 ? string() : to_string(i))+".bin").mode(atlas,false);
    }
    // dials41.inc maps all 21 cars onto these seven distinct instrument sets.
    for (string id : {"CELICA","CIVIC","GOLF","IMPREZA","INTEGRA","M3GTR","S2000"}) {
        string car = id=="M3GTR" ? "SUPRA" : id;
        VehicleSpec spec;
        if (!load_race_hud_atlas(root,atlas,error,false,false,false,1210) ||
            !load_race_vehicle_spec(root/"Global/GLOBALB.BUN",car,{},spec,error) ||
            (id=="M3GTR" && !apply_m3_handling(spec,error)) ||
            !load_race_drag_hud(root,car,spec.handling,atlas,error))
            throw runtime_error(error);
        Writer("romfs/hud-"+id+".bin").mode(atlas,true);
    }
}
