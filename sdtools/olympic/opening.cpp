// Reuse the same scene, motion, interpolation and grounding as the other ports.
// Expose only this translation unit's asset decoder for the portable cache.
#include "nfsu/draw_commands.h"
#include "nfsu/race_session.h"
#define private public
#include "nfsu/start_crowd.h"
#undef private
#include "nfsu/event0_setup.h"
#include "nfsu/career.h"
#include "start_crowd.cpp"
#include <cstdio>
#include <set>
#include "nfsu/race_setup.h"
#include "nfsu/posix_file_system.h"
namespace opening {
using namespace nfsu;
using namespace std;
using U = unsigned;
struct PixelMap {
    U id, w, h;
    vector<unsigned short> pixels;
};
struct Key {
    U track, id, offset;
};
struct Header {
    U tag = 0x1233464f;
    U sizes[10]{};
    U ids[10][64]{};
    U total = 0;
    Key records[768]{};
};
static_assert(sizeof(Header) == 11824);
static void check(bool ok) {
    if (!ok) throw runtime_error("start cache");
}
struct Cache {
    FILE *f;
    template <class T> void data(const T *values, size_t n) {
        static_assert(is_trivially_copyable_v<T>);
        if (!n) return;
        check(fwrite(values, sizeof(T), n, f) == n);
    }
    template <class T> void one(const T &t) { data(&t, 1); }
    template <class T> void many(const vector<T> &v, U max = 65536) {
        check(v.size() <= max);
        const U n = v.size();
        one(n);
        if (n * sizeof(T) < 1024) {
            data(v.data(), n);
            return;
        }
        // The reader follows an absolute back-reference for repeated large arrays.
        // Maintain distinct banks by element type, in first-use order.
        const long position = ftell(f);
        check(position >= 0);
        U off = U(position) + 4;
        static map<string, U> bank;
        auto ref = bank.emplace(string(reinterpret_cast<const char *>(v.data()), n * sizeof(T)), off);
        U loc = ref.first->second;
        one(loc);
        if (ref.second) data(v.data(), n);
    }
    template <class T> void count(const vector<T> &v, U max) {
        check(v.size() <= max);
        const U n = v.size();
        one(n);
    }
    void io(const StartCrowd::Data &d, vector<PixelMap> &paint) {
        one(d.post_go_frames);
        one(d.go_frame);
        one(d.release_frame);
        one(d.animated_slots);
        one(d.release_cars);
        many(d.camera_poses);
        many(d.car_poses);
        many(d.car_travel);
        vector<U> cuts(d.camera_cuts.begin(), d.camera_cuts.end());
        many(cuts);
        U cars = bool(d.car_keys);
        one(cars);
        if (cars) {
            for (const auto &v : d.car_keys->slots)
                many(v);
        }
        count(d.clips, 64);
        for (auto &c : d.clips) {
            one(c.speed);
            many(c.mesh.vertices);
            many(c.mesh.indices, 262144);
            many(c.mesh.textures);
            count(c.mesh.materials, 128);
            for (auto &m : c.mesh.materials) {
                one(m.first_index);
                one(m.index_count);
                one(m.texture_slot);
            }
            many(c.skeleton.inverse, 256);
            many(c.skeleton.parent, 256);
            count(c.frames, 2048);
            check(!c.frames.empty());
            vector<eagl::Pose> flat;
            for (auto &p : c.frames)
                flat.insert(flat.end(), p.begin(), p.end());
            many(flat, 256 * 2048);
            auto bones = c.skeleton.parent.size();
            check(bones && flat.size() == bones * c.frames.size());
        }
        count(d.actors, 64);
        for (const auto &a : d.actors) {
            check(a.clip < d.clips.size());
            one(a.local);
            one(U(a.clip));
            one(U(a.starter));
        }
        for (auto &t : d.textures.textures)
            if (t.valid) {
                PixelMap p{t.hash, t.width, t.height, {}};
                check(p.w >= 8 && p.h >= 8 && !(p.w & (p.w - 1)) && !(p.h & (p.h - 1)));
                const U shrink = p.w >= 256 && p.h >= 256 ? 2u : 1u;
                p.w /= shrink;
                p.h /= shrink;
                p.pixels.resize(p.w * p.h);
                auto inter = [](U v) { return (v & 1) | ((v & 2) << 1) | ((v & 4) << 2); };
                for (U y = 0; y < p.h; y++)
                    for (U x = 0; x < p.w; x++) {
                        unsigned v[4]{};
                        for (U j = 0; j < shrink; j++)
                            for (U i = 0; i < shrink; i++) {
                                auto o = ((y * shrink + j) * t.width + x * shrink + i) * 4;
                                for (U k = 0; k < 4; k++)
                                    v[k] += t.rgba[o + k];
                            }
                        for (auto &u : v)
                            u = (u + shrink * shrink / 2) / (shrink * shrink);
                        U j = y;
                        p.pixels[(j & ~7u) * p.w + (x & ~7u) * 8 + inter(x) + 2 * inter(j)] =
                            ((v[0] >> 3) << 11) | ((v[1] >> 3) << 6) | ((v[2] >> 3) << 1) | (v[3] >> 7);
                    }
                paint.push_back(move(p));
            }
        count(paint, 128);
        for (auto &m : paint) {
            one(m.id);
            one(m.w);
            one(m.h);
            many(m.pixels, 1024 * 1024);
            check(m.w * m.h == m.pixels.size());
        }
        one(U(0x09234fab));
    }
};
int export_all(const filesystem::path &root) {
    Header h;
    auto &fs = posix_file_system();
    for (const auto &c : file_chunks(fs, root / "Global/INGAMEB.BUN"))
        if (c.id == 0x34036) {
            auto bytes = read_range(fs, root / "Global/INGAMEB.BUN", c.at, c.end - c.at);
            eagl::View b(bytes);
            U off = 96;
            for (U i = 0; i < 10; i++) {
                h.sizes[i] = b.u32(4 * i);
                check(h.sizes[i] && h.sizes[i] <= 64);
                for (U j = 0; j < h.sizes[i]; j++, off += 4)
                    h.ids[i][j] = b.u32(off);
            }
        }
    check(h.sizes[9] > 0);
    string err;
    auto out = fopen("romfs/opening.bin", "wb");
    check(out);
    Cache io{out};
    io.one(h);
    set<pair<U, U>> done;
    // The single shared start scene bank begins with the Olympic intro.
    // Preserve career and round order for the offsets and deduplicated arrays.
    for (U event = 0; event <= kCareerLastEvent; ++event) {
        if (event == 85) continue; // No playable grid for this career number.
        SupportedRaceSelection r;
        for (U rnd = 0; rnd == 0 || rnd < r.count; ++rnd) {
            check(supported_race_selection(event, rnd, r));
            if (r.type == RaceType::drag) continue;
            auto track = r.slot.track;
            set<U> ids;
            if (event == 0 || r.type == RaceType::drift)
                ids.insert(event ? kFirstDriftStartScene : 2338);
            else {
                const auto setup = load_race_grid_setup(
                    root / "FrontEnd/FrontB.lzc", root / "Global/GLOBALB.BUN",
                    root / "Tracks" / track_bundle_file_name(track), event, "MIATA", 1, rnd);
                if (!setup.ok()) throw runtime_error("cannot read grid for event " + to_string(event));
                const U racers = setup.descriptor->racer_count;
                for (unsigned position = 1; position <= racers; position++) {
                    U list = road_start_playlist(racers, position);
                    check(list < 10);
                    ids.insert(h.ids[list], h.ids[list] + h.sizes[list]);
                }
            }
            check(!ids.empty());
            for (U id : ids)
                if (done.emplace(track, id).second) {
                    StartCrowd a;
                    if (!a.load(fs, root, err, id, track, r.region))
                        throw runtime_error(to_string(track) + " " + to_string(id) + " " + err);
                    auto &d = *a.data_;
                    U off = ftell(out);
                    check(h.total < 768);
                    h.records[h.total++] = {U(track), id, off};
                    vector<PixelMap> paint;
                    io.io(d, paint);
                }
        }
    }
    const auto length = ftell(out);
    check(length > 0);
    for (long i = length; i % 16; ++i)
        check(fputc(0, out) != EOF);
    check(fseek(out, 0, SEEK_SET) == 0);
    io.one(h);
    check(fclose(out) == 0);
    printf("opening scenes %u\n", h.total);
    return 0;
}
} // namespace opening
int main(int argc, char **argv) try {
    return argc == 2 ? opening::export_all(argv[1]) : 2;
} catch (std::exception &e) {
    fprintf(stderr, "ERROR %s\n", e.what());
    return 1;
}
