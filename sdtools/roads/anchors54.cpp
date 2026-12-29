// Match the collision placements against the edition's own permanent
// draw stream. The packer uses the same transform and round-to-even XYZ.
#include "nfsu/posix_file_system.h"
#include "nfsu/race_props.h"
#include "nfsu/track_slice.h"
#include "nfsu/track_zones.h"
#include "../../port/league.h"

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

using namespace nfsu;

int main(int argc, char** argv) try {
    if (argc != 2) return 2;
    std::set<unsigned> seen;
    for (const auto& r : league::slots) {
        if (!seen.insert(r.road).second) continue;
        std::cout << "R " << r.road << ' ' << r.x << ' ' << r.y << ' ' << r.unit << '\n';
        // Drift grids also serialize RaceProps (field/skid.cpp).

        const std::string file = "TRACKB" + std::to_string(r.track) + ".lzc";
        using Key = std::pair<unsigned, unsigned>;
        std::map<Key, unsigned> models;
        std::string error;
        for (int direction = 0; direction < 2; ++direction) {
            RaceProps props;
            if (!props.load(argv[1], error, file, int(r.track), direction))
                throw std::runtime_error(error);
            for (const auto& p : props.objects()) {
                auto key = Key(p.section, p.instance);
                if (models.emplace(key, p.model).first->second != p.model)
                    throw std::runtime_error("inconsistent prop model");
                std::cout << "P " << p.section << ' ' << p.instance << ' ' << p.model
                          << ' ' << int(p.mirrored) << std::hexfloat;
                const auto& body = p.state.rigid_body;
                for (auto x : body.position) std::cout << ' ' << x;
                for (auto x : p.spec.handling.centre_of_mass) std::cout << ' ' << x;
                for (const auto& axis : body.axes) for (auto x : axis) std::cout << ' ' << x;
                for (const auto& axis : p.mesh_to_body) for (auto x : axis) std::cout << ' ' << x;
                std::cout << '\n';
            }
        }

        TrackSlice track;
        if (!load_track_slice(posix_file_system(), argv[1], track, error, nullptr, nullptr,
                              r.event, false, r.round, TrackStreamSet::permanent))
            throw std::runtime_error(error);
        const auto& region = track.scene.region;
        std::set<Key> fixed;
        for (const auto& inst : track.scene.instances) {
            const Key key(inst.section_number, unsigned(inst.instance_index));
            if (!models.count(key)) continue;
            const auto& mesh = region.meshes.at(inst.mesh);
            const auto& m = inst.transform;
            for (const auto& g : region.draws) {
                if (g.mesh != inst.mesh || !g.index_count) continue;
                std::uint32_t hash = 2166136261u;
                for (unsigned j = 0; j < g.index_count; j += 3) {
                    const auto& tri = mesh.triangles.at((g.first_index + j) / 3);
                    for (auto idx : {tri.a, tri.b, tri.c}) {
                        const auto& p = mesh.vertices.at(idx);
                        for (unsigned k = 0; k < 3; ++k) {
                            float v = p.px * m.linear[k] + p.pz * m.linear[k + 3] +
                                      p.py * m.linear[k + 6] + m.translation[k];
                            v = std::nearbyint((v - (k == 0 ? r.x : k == 1 ? r.y : 0)) * r.unit);
                            if (!(v >= -32767 && v <= 32767))
                                throw std::runtime_error("prop position outside packed range");
                            hash = (hash ^ std::uint16_t(int(v))) * 16777619u;
                        }
                    }
                }
                std::cout << "G " << key.first << ' ' << key.second << ' '
                          << g.index_count << ' ' << hash << '\n';
                fixed.insert(key);
            }
        }

        // Some objects are visible only inside authored camera zones.
        std::set<unsigned> sections;
        for (const auto& pair : models)
            if (!fixed.count(pair.first)) sections.insert(pair.first.first);
        if (sections.empty()) continue;
        std::vector<unsigned char> image;
        auto zones = load_track_zones(std::filesystem::path(argv[1]) / "Tracks" / file, image);
        if (!zones.ok()) throw std::runtime_error("missing prop visibility zones");
        for (const auto& zone : zones.zones) {
            const auto& polygon = zones.polygons.at(zone.polygon_index);
            for (int i = 0; i < zone.section_count; ++i) {
                if (!sections.count(zone.sections[i])) continue;
                std::cout << "Z " << zone.sections[i] << std::hexfloat;
                for (int j = 0; j < polygon.vertex_count; ++j)
                    std::cout << ' ' << polygon.vertices[j][0] << ' ' << polygon.vertices[j][1];
                std::cout << '\n';
            }
        }
    }
    return std::cout.flush() ? 0 : 1;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
