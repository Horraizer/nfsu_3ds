#include "nfsu/track_ground.h"
#include "nfsu/race_events.h"
#include <fstream>
#include <algorithm>
#include <array>
#include <cstring>
#include <vector>
struct P {
    float x, y, z;
};
struct V {
    float x, y, z, u, v;
    unsigned char r, g, b, a;
};
struct Batch {
    unsigned start, count, tex, car;
    float x, y, z, r;
};
struct SliceKey {
    size_t vb, ib, fv, fi, count, tex;
    float m[16];
    bool operator<(const SliceKey &b) const { return memcmp(this, &b, sizeof b) < 0; }
};
struct Way {
    float x, y, z, s;
};
struct Snap {
    float s;
    unsigned start, count;
};
using U = unsigned;
template <class T> void writev(std::ofstream &f, const std::vector<T> &v) {
    U n = v.size();
    f.write((char *)&n, 4);
    f.write((char *)v.data(), n * sizeof(T));
}
#include "nfsu/posix_file_system.h"
#include "nfsu/race_gpu_scene.h"
#include <cstdio>
#include <cmath>
#include <map>
#include <set>
#include <stdexcept>
using namespace nfsu;
namespace fs = std::filesystem;
int main(int argc, char **argv) try {
    // The original drift grid retains its own pre-race survey (key 3).
    bool legacy = argc == 5 && std::string(argv[4]) == "legacy";
    if (argc != 4 && !legacy)
        return 1;
    unsigned rnd = std::stoul(argv[3]);
    unsigned ev = std::stoul(argv[2]);
    SupportedRaceSelection pick;
    if (!supported_race_selection(ev, rnd, pick))
        return 2;
    std::string err;
    auto ok = [&](bool t) {
        if (!t)
            throw std::runtime_error(err);
    };
    fs::path root = argv[1];
    auto gpu = std::make_unique<RaceGpuScene>();
    auto run = std::make_unique<RaceRun>();
    auto frame = std::make_unique<RaceGpuFrame>();
    gpu->set_sky(false);
    // The post-start drift survey uses the race wheel phases. Cinematic
    // wheel travel must not rotate the shared car vertices in that mesh.
    if (!legacy && pick.slot.track >= 1300)
        gpu->set_start_scenes_enabled(false);
    ok(gpu->set_original_draw_distance(true));
    ok(gpu->load(posix_file_system(), root, err, nullptr, nullptr, false, false, true, nullptr,
                 nullptr, ev, false, rnd));
    ok(run->set_event(ev, err, rnd));
    if (pick.slot.track < 1300)
        ok(run->set_free_drive(true, err));
    ok(run->prepare_metadata(root, err));
    ok(run->start(root, gpu->track(), err));
    if (!legacy && pick.slot.track >= 1300)
        for (int t = 0; t < 510; ++t) {
            GamepadFrame f{};
            f.pads[0].connected = true;
            f.time_us = t * 1000000LL / 60;
            ok(run->simulate_frame(f, 1. / 60., err));
            ok(run->commit(err));
        }
    auto &session = run->session();
    RaceRouteDriver driver(RaceDrivingLine::event1_forward);
    auto &cmd = frame->commands;
    std::map<SliceKey, U> cache;
    std::map<size_t, U> tex;
    std::vector<std::vector<unsigned char>> textures;
    std::vector<V> verts;
    std::vector<Batch> batches;
    std::vector<Way> path;
    std::vector<Snap> snaps;
    std::vector<U> calls;
    auto pos = session.car().position;
    float dist = 0;
    std::ofstream meta("materials.txt");
    std::ofstream flags("flags31.txt");
    auto snap = [&] {
        ok(gpu->frame(session, *frame, err));
        auto &res = cmd.resource_table().resources;
        Snap sn{dist, U(calls.size()), 0};
        for (size_t i = 0; i < cmd.draw_count(); ++i) {
            auto v = cmd.draw_view(i);
            auto &h = v.definition;
            bool car = i >= frame->track_draws;
            if ((!v.submit && !car) ||
                (car && (snaps.size() ||
                         (h.name.find("race-car/") != 0 && h.name.find("race-shadow/") != 0))))
                continue;
            auto m = v.placement.rows;
            SliceKey key{h.vertex_resource, h.index_resource, h.first_vertex,
                         h.first_index,     h.index_count,    h.texture_resource};
            std::copy_n(m, 16, key.m);
            auto pair = cache.emplace(key, U(batches.size()));
            if (!car)
                calls.push_back(pair.first->second);
            if (!pair.second)
                continue;
            auto &vb = res.at(key.vb);
            auto &ib = res.at(key.ib);
            auto idx = (const unsigned short *)ib.data + key.fi;
            if (!vb.data || !ib.data || key.fi + key.count > ib.elements || key.count % 3)
                throw std::runtime_error("index bounds");
            auto t = tex.emplace(key.tex, U(tex.size()));
            if (t.second) {
                std::vector<unsigned char> blob(8 * 8 * 4, 255);
                U w = 8, y = 8, fmt = 0;
                if (key.tex != kNoHandle) {
                    auto &tr = res.at(key.tex);
                    w = tr.texture.width;
                    y = tr.texture.height;
                    fmt = U(tr.texture.format);
                    if (!w || !y || !tr.data)
                        throw std::runtime_error("texture");
                    blob.assign(tr.data, tr.data + tr.bytes);
                }
                U hdr[] = {w, y, fmt};
                blob.insert(blob.begin(), (unsigned char *)hdr, (unsigned char *)(hdr + 3));
                textures.push_back(std::move(blob));
            }
            meta << batches.size() << " " << t.first->second << " " << h.pipeline.name << " "
                 << h.program->name << " " << v.material.alpha[3] << " "
                 << v.material.environment_min[3] << " " << h.name << "\n";
            if (!car && !v.track_instance)
                throw std::runtime_error("non-instance");
            flags << batches.size() << " "
                  << (car ? 0 : gpu->track().scene.instances.at(v.instance).instance_flags) << " "
                  << v.instance << " " << h.group << " " << key.count << "\n";
            Batch batch{U(verts.size()), U(key.count), t.first->second, U(car)};
            for (size_t j = 0; j < key.count; j++) {
                size_t k = key.fv + idx[j];
                if (k >= vb.elements)
                    throw std::runtime_error("vertex bounds");
                auto decode = [&](const auto &p) {
                    auto f = [&](int q) {
                        return p.px * m[q] + p.pz * m[q + 4] + p.py * m[q + 8] + m[q + 12];
                    };
                    float x = f(0), y = f(1), z = f(2);
                    auto c = p.color;
                    int r = c[2], g = c[1], b = c[0], a = c[3];
                    if (car) {
                        x -= pos.x;
                        y -= pos.y;
                        z -= pos.z;
                        if constexpr (std::is_same_v<std::decay_t<decltype(p)>, MeshVertex>) {
                            float nz = p.nx * m[2] + p.nz * m[6] + p.ny * m[10];
                            float nx = p.nx * m[0] + p.nz * m[4] + p.ny * m[8];
                            float ny = p.nx * m[1] + p.nz * m[5] + p.ny * m[9];
                            float shine = powf(std::max(0.f, 1.f - fabsf(nz - .48f)), 6);
                            float bright = std::clamp(
                                162 + 72 * nz + 24 * nx - 17 * ny + 48 * shine, 58.f, 255.f);
                            r = g = U(bright);
                            b = U(std::min(255.f, bright + 9));
                            a = 255;
                        }
                    } else {
                        r = std::min(r * 2, 255);
                        g = std::min(g * 2, 255);
                        b = std::min(b * 2, 255);
                        a = 255;
                    }
                    batch.x += x;
                    batch.y += y;
                    batch.z += z;
                    return V{x,
                             y,
                             z,
                             p.u,
                             p.v,
                             (unsigned char)r,
                             (unsigned char)g,
                             (unsigned char)b,
                             (unsigned char)a};
                };
                if (vb.element_bytes == sizeof(MeshVertex))
                    verts.push_back(decode(((const MeshVertex *)vb.data)[k]));
                else if (vb.element_bytes == sizeof(TrackVertex))
                    verts.push_back(decode(((const TrackVertex *)vb.data)[k]));
                else
                    throw std::runtime_error("stride");
            }
            if (!batch.count)
                throw std::runtime_error("empty");
            batch.x /= batch.count;
            batch.y /= batch.count;
            batch.z /= batch.count;
            for (size_t j = batch.start; j < verts.size(); j++) {
                auto &p = verts[j];
                float x = p.x - batch.x, y = p.y - batch.y, z = p.z - batch.z;
                batch.r = std::max(batch.r, sqrtf(x * x + y * y + z * z));
            }
            batches.push_back(batch);
        }
        sn.count = U(calls.size()) - sn.start;
        snaps.push_back(sn);
    };
    auto &route = session.course().route;
    printf("track=%d start=%.2f %.2f %.2f length=%.2f\n", run->track_number(), pos.x, pos.y, pos.z,
           route.spline.path_length);
    fflush(stdout);

    using namespace std;
    const auto &course = session.course();
    WetRoadLamps lamps;
    ok(load_wet_road_lamps(root, course.world, lamps, err, pick.slot.track));
    ofstream night("night.txt");
    for (auto &k : lamps.car_lights)
        night << fixed << "C " << k.position[0] << " " << k.position[1] << " " << k.position[2]
              << " " << k.rgb[0] << " " << k.rgb[1] << " " << k.rgb[2] << endl;
    for (auto &k : lamps.lights)
        night << fixed << "L " << k.position[0] << " " << k.position[1] << " " << k.position[2]
              << " " << k.reflected_height << endl;
    auto &spline = route.spline;
    TrackGroundCache cacheGround;
    float z = pos.z;
    auto &cam = const_cast<ChaseCameraView &>(session.camera());
    auto &actor = const_cast<VehicleState &>(session.car());
    int n = spline.count - (spline.open ? 1 : 0);
    printf("nodes %d open %d reverse %d\n", n, spline.open, spline.reverse);
    vector<Way> raw;
    for (int j = 0; j <= n * 60; j++) {
        float a[3];
        evaluate_track_path(spline, (spline.reverse ? n * 60 - j : j) / 60.f, 0, a);
        if (!raw.empty() && hypot(a[0] - raw.back().x, a[1] - raw.back().y) < 1.3)
            continue;
        raw.push_back({a[0], a[1], 0, 0});
    }
    unsigned first = 0;
    if (!spline.open)
        for (unsigned j = 1; j < raw.size(); j++)
            if (hypot(raw[j].x - pos.x, raw[j].y - pos.y) <
                hypot(raw[first].x - pos.x, raw[first].y - pos.y))
                first = j;
    for (unsigned j = 0; j < raw.size(); j++) {
        Way w = raw[(first + j) % raw.size()];
        if (!path.empty())
            dist += hypot(w.x - path.back().x, w.y - path.back().y);
        TrackContact tc{};
        if (query_track_ground(course.world, {w.x, w.y, z + .7}, cacheGround, tc))
            z = tc.point[2] + .48;
        w.z = z;
        w.s = dist;
        path.push_back(w);
        if (!snaps.empty() && dist - snaps.back().s < 12)
            continue;
        actor.position = {w.x, w.y, z};
        cam.pivot = actor.position;
        cam.eye = {w.x, w.y, z + 1.8};
        cam.up = {0., 0., 1.};
        cam.fov = legacy ? 16384 : 19200;
        for (int dir = 0; dir < 4; dir++) {
            cam.forward = {cos(dir * 1.57079632679), sin(dir * 1.57079632679), 0.};
            if (!legacy)
                cam.heading = static_cast<uint16_t>(dir * 16384);
            if (!legacy)
                cam.pitch = 0;
            snap();
        }
        if (!legacy && snaps.size() == 4) {
            for (int k = 0; k < 4; k++) {
                auto a = snaps[k], b = snaps[(k + 1) % 4];
                if (a.count == b.count &&
                    std::equal(calls.begin() + a.start, calls.begin() + a.start + a.count,
                               calls.begin() + b.start))
                    throw std::runtime_error("same view");
                printf("D%d=%u ", k, a.count);
            }
        }
        if (snaps.size() % 400 == 0)
            printf("dist %.1f %.1f %.1f %.1f batches %zu verts %zu\n", dist, w.x, w.y, z,
                   batches.size(), verts.size());
    }
    printf("batches=%zu indices=%zu\n", batches.size(), verts.size());
    std::ofstream out("drive.raw", std::ios::binary);
    writev(out, path);
    writev(out, snaps);
    writev(out, calls);
    writev(out, batches);
    writev(out, verts);
    n = textures.size();
    out.write((char *)&n, 4);
    for (auto &t : textures)
        writev(out, t);
    out.close();
    if (!out)
        throw std::runtime_error("disk");
    printf("done %.1fm, %zu path samples, %zu snapshots, %u textures\n", dist, path.size(),
           snaps.size(), n);
} catch (std::exception &e) {
    fprintf(stderr, "ERROR %s\n", e.what());
    return 1;
}
