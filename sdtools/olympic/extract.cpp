#include <algorithm>
#include <array>
#include <cstring>
#include <vector>
#include "nfsu/posix_file_system.h"
#include "nfsu/race_gpu_scene.h"
#include <cstdio>
#include <cmath>
#include <map>
#include <set>
#include <fstream>
#include <stdexcept>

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
using namespace nfsu;
namespace fs = std::filesystem;
int main(int argc, char **argv) try {
    if (argc != 2) return 1;
    std::string err;
    auto ok = [&](bool t) {
        if (!t) throw std::runtime_error(err);
    };
    fs::path root = argv[1];
    auto gpu = std::make_unique<RaceGpuScene>();
    auto run = std::make_unique<RaceRun>();
    auto frame = std::make_unique<RaceGpuFrame>();
    gpu->set_sky(false);
    ok(gpu->set_original_draw_distance(true));
    ok(gpu->load(posix_file_system(), root, err, nullptr, nullptr, false, false, true));
    ok(run->set_free_drive(true, err));
    ok(run->prepare_metadata(root, err));
    ok(run->start(root, gpu->track(), err));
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
    // The free-drive pass and the intro use the same track collision and lamps.
    // Keep only the support corners required by the road coverage calculation.
    const auto &world = session.course().world;
    std::ofstream support("support.raw", std::ios::binary);
    for (const auto &poly : world.collision.polygons) {
        for (auto &corner : poly.corner) {
            float xyz[] = {corner[0], corner[1], corner[2]};
            // Undo the collision engine's tall-wall extension.
            if (poly.unknown0[3] & 4) xyz[2] *= .25f;
            support.write(reinterpret_cast<const char *>(xyz), sizeof xyz);
        }
    }
    support.close();
    WetRoadLamps lamps;
    ok(load_wet_road_lamps(root, world, lamps, err, run->track_number()));
    std::ofstream night("night.txt");
    // Preserve the six-place decimal interchange used for the projection.
    night << std::fixed;
    for (const auto &k : lamps.car_lights)
        night << "C " << k.position[0] << " " << k.position[1] << " " << k.position[2] << " "
              << k.rgb[0] << " " << k.rgb[1] << " " << k.rgb[2] << "\n";
    for (const auto &k : lamps.lights)
        night << "L " << k.position[0] << " " << k.position[1] << " " << k.position[2] << " "
              << k.reflected_height << "\n";
    night.close();
    if (!support || !night) throw std::runtime_error("writing support or lamp data");
    std::ofstream meta("materials.txt");
    auto snap = [&] {
        ok(gpu->frame(session, *frame, err));
        auto &res = cmd.resource_table().resources;
        Snap sn{dist, U(calls.size()), 0};
        for (size_t i = 0; i < cmd.draw_count(); ++i) {
            auto v = cmd.draw_view(i);
            auto &h = v.definition;
            bool car = i >= frame->track_draws;
            if (!v.submit || (car && (snaps.size() || (h.name.find("race-car/") != 0 &&
                                                       h.name.find("race-shadow/") != 0))))
                continue;
            auto m = v.placement.rows;
            SliceKey key{h.vertex_resource, h.index_resource, h.first_vertex,
                         h.first_index,     h.index_count,    h.texture_resource};
            std::copy_n(m, 16, key.m);
            auto pair = cache.emplace(key, U(batches.size()));
            if (!car) calls.push_back(pair.first->second);
            if (!pair.second) continue;
            auto &vb = res.at(key.vb);
            auto &ib = res.at(key.ib);
            if (!vb.data || !ib.data || key.fi + key.count > ib.elements || key.count % 3)
                throw std::runtime_error("index bounds");
            auto idx = (const unsigned short *)ib.data + key.fi;
            auto t = tex.emplace(key.tex, U(tex.size()));
            if (t.second) {
                std::vector<unsigned char> blob(8 * 8 * 4, 255);
                U w = 8, y = 8, fmt = 0;
                if (key.tex != kNoHandle) {
                    auto &tr = res.at(key.tex);
                    w = tr.texture.width;
                    y = tr.texture.height;
                    fmt = U(tr.texture.format);
                    if (!w || !y || !tr.data) throw std::runtime_error("texture");
                    blob.assign(tr.data, tr.data + tr.bytes);
                }
                U hdr[] = {w, y, fmt};
                blob.insert(blob.begin(), (unsigned char *)hdr, (unsigned char *)(hdr + 3));
                textures.push_back(std::move(blob));
            }
            meta << batches.size() << " " << t.first->second << " " << h.pipeline.name << " "
                 << h.program->name << " " << v.material.alpha[3] << " "
                 << v.material.environment_min[3] << " " << h.name << "\n";
            Batch batch{U(verts.size()), U(key.count), t.first->second, U(car)};
            for (size_t j = 0; j < key.count; j++) {
                size_t k = key.fv + idx[j];
                if (k >= vb.elements) throw std::runtime_error("vertex bounds");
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
                            float bright =
                                std::clamp(162 + 72 * nz + 24 * nx - 17 * ny + 48 * shine, 58.f, 255.f);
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
            if (!batch.count) throw std::runtime_error("empty");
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
    const auto &route = session.course().route;
    printf("track=%d start=%.2f %.2f %.2f length=%.2f\n", run->track_number(), pos.x, pos.y, pos.z,
           route.spline.path_length);
    fflush(stdout);
    auto last = pos;
    for (int i = 0; i < 50000; i++) {
        auto p = session.car().position;
        if (path.empty() || hypot(p.x - last.x, p.y - last.y) >= 1.2) {
            dist += hypot(p.x - last.x, p.y - last.y);
            last = p;
            if (dist > 500 && hypot(p.x - pos.x, p.y - pos.y) < 1.7) break;
            path.push_back({float(p.x), float(p.y), float(p.z), dist});
            if (snaps.empty() || dist - snaps.back().s >= 9) snap();
        }
        if (i % 4000 == 0) {
            printf("step %d s=%.2f p=%.1f %.1f %.1f batches=%zu verts=%zu tex=%zu\n", i, dist, p.x, p.y,
                   p.z, batches.size(), verts.size(), tex.size());
            fflush(stdout);
        }
        ok(run->simulate(driver.sample(session), err));
        ok(run->commit(err));
    }
    meta.close();
    if (!meta) throw std::runtime_error("writing material data");
    std::ofstream out("drive.raw", std::ios::binary);
    writev(out, path);
    writev(out, snaps);
    writev(out, calls);
    writev(out, batches);
    writev(out, verts);
    U n = textures.size();
    out.write((char *)&n, 4);
    for (auto &t : textures)
        writev(out, t);
    out.close();
    if (!out) throw std::runtime_error("disk");
    printf("done %.1fm, %zu path samples, %zu snapshots, %u textures\n", dist, path.size(),
           snaps.size(), n);
} catch (std::exception &e) {
    fprintf(stderr, "ERROR %s\n", e.what());
    return 1;
}
