#pragma once
#include "nfsu/vehicle_track.h"
#include <cstdio>
#include <type_traits>
#include <cstdint>
#include <cstddef>
#include <array>
#include <algorithm>
namespace square {
using namespace nfsu;
using U32 = std::uint32_t;
// Only records with fixed-width members are shared with the handheld.
// Reconstruct indices on load. No pointers, host-sized indices or containers cross.
struct Poly {
    unsigned char flags[4];
    float corners[4][3];
};
struct Cell {
    float center[2];
    U32 first, count;
};
struct Node {
    std::uint16_t entries[4];
    float center[2], extent;
    U32 depth;
};
struct Pack {
    U32 signature = 0x33514850;
    U32 abi[13] = {sizeof(VehicleSpec),
                   sizeof(VehicleHandling),
                   offsetof(VehicleSpec, approx),
                   offsetof(VehicleSpec, aero),
                   offsetof(VehicleSpec, nitrous),
                   offsetof(VehicleSpec, damage_layout),
                   sizeof(VehicleSupportFace),
                   sizeof(Poly),
                   sizeof(Cell),
                   sizeof(Node),
                   sizeof(TrackPathRecord),
                   sizeof(TrackPathNode),
                   sizeof(TrackMarker)};
    U32 polys = 0, cells = 0, indices = 0, nodes = 0, faces = 0;
};
static_assert(sizeof(Poly) == 52 && sizeof(Cell) == 16 && sizeof(Node) == 24);
static_assert(std::is_trivially_copyable_v<VehicleSpec>);
static_assert(sizeof(Pack) == 76 && sizeof(VehicleSpec) == 824 && sizeof(VehiclePose) == 48);
static_assert(sizeof(TrackPathNode) == 32 && sizeof(TrackPathRecord) == 48);
template <bool write, typename T> bool block(FILE *f, T *data, size_t n = 1) {
    static_assert(std::is_trivially_copyable_v<T>);
    if (!n)
        return true;
    if constexpr (write) {
        // Include the handheld ABI padding in the stream, but never the
        // contents left there by the host compiler or allocator.
        if constexpr (std::is_class_v<T>)
            for (size_t i = 0; i < n; ++i) {
                __builtin_clear_padding(data + i);
                // Some GCC versions miss the gap after the nested sectors array.
                if constexpr (std::is_same_v<T, VehicleSpec>) {
                    static_assert(offsetof(CarDamageLayout, anchors) == 32);
                    reinterpret_cast<unsigned char *>(&data[i].damage_layout)[31] = 0;
                }
            }
        return fwrite(data, sizeof(T), n, f) == n;
    } else
        return fread(data, sizeof(T), n, f) == n;
}
template <bool save, class T> bool sequence(FILE *f, std::vector<T> &vals, U32 limit) {
    U32 n = vals.size();
    if (!block<save>(f, &n) || n > limit)
        return false;
    if constexpr (!save)
        vals.resize(n);
    return block<save>(f, vals.data(), n);
}
template <bool save> bool route(FILE *f, VehicleTrackCourse &c, int laps, int direction, int skip) {
    auto &t = c.track;
    if (!sequence<save>(f, t.paths, 2048) || !sequence<save>(f, t.nodes, 20000) ||
        !sequence<save>(f, t.markers, 16384))
        return false;
    U32 nz = t.zones.size();
    if (!block<save>(f, &nz) || nz > 4096)
        return false;
    if constexpr (!save)
        t.zones.resize(nz);
    for (auto &z : t.zones) {
        if (!block<save>(f, &z.type) || !block<save>(f, &z.point) || !block<save>(f, &z.direction) ||
            !block<save>(f, &z.height) || !block<save>(f, &z.direction_filter) ||
            !block<save>(f, &z.distances) || !block<save>(f, &z.box_min) || !block<save>(f, &z.box_max) ||
            !block<save>(f, &z.vertex_count) || !sequence<save>(f, z.vertices, 32768) ||
            !block<save>(f, &z.drift_first) || !block<save>(f, &z.drift_later) ||
            !block<save>(f, &z.traffic_spacing))
            return false;
    }
    if constexpr (!save) {
        t.valid = true;
        std::string error;
        c.has_route = build_race_route(t, laps, direction, skip, c.route, error);
        if (!c.has_route)
            return false;
    }
    return true;
}
template <bool save>
bool transfer(FILE *f, VehicleTrackCourse &c, VehicleSpec &spec, int laps = 2, int direction = 0,
              int skip = 0) {
    auto &m = c.world.collision;
    Pack p;
    if constexpr (save) {
        p.polys = m.polygons.size();
        p.cells = m.cells.size();
        p.indices = m.indices.size();
        p.nodes = m.nodes.size();
        p.faces = c.support_faces.size();
    }
    Pack check;
    if (!block<save>(f, &p) || p.signature != check.signature ||
        !std::equal(p.abi, p.abi + 13, check.abi) || !p.polys || p.polys > 65000 || !p.cells ||
        p.cells > 65536 || !p.indices || p.indices > 800000 || !p.nodes || p.nodes > 65536 ||
        p.faces > 8192)
        return false;
    if (!block<save>(f, &spec) || !block<save>(f, &c.start.ground) || !block<save>(f, &c.start.heading) ||
        !block<save>(f, &c.start.speed))
        return false;
    if constexpr (!save) {
        m.polygons.resize(p.polys);
        m.cells.resize(p.cells);
        m.nodes.resize(p.nodes);
        m.indices.resize(p.indices);
        c.support_faces.resize(p.faces);
    }
    for (U32 i = 0; i < p.polys; i++) {
        auto &a = m.polygons[i];
        Poly b;
        if constexpr (save) {
            std::copy_n(a.unknown0, 4, b.flags);
            for (int j = 0; j < 4; j++) {
                std::copy_n(a.corner[j], 3, b.corners[j]);
                // build_track_contact_world will extend tall walls once.
                if (b.flags[3] & 4)
                    b.corners[j][2] *= .25f;
            }
        }
        if (!block<save>(f, &b))
            return false;
        if constexpr (!save) {
            a.index = i;
            std::copy_n(b.flags, 4, a.unknown0);
            for (int j = 0; j < 4; j++)
                std::copy_n(b.corners[j], 3, a.corner[j]);
        }
    }
    for (U32 i = 0; i < p.cells; i++) {
        auto &a = m.cells[i];
        Cell b;
        if constexpr (save)
            b = {{a.center[0], a.center[1]}, a.first_index, a.index_count};
        if (!block<save>(f, &b) || b.first > p.indices || b.count > p.indices - b.first)
            return false;
        if constexpr (!save) {
            a.index = i;
            std::copy_n(b.center, 2, a.center);
            a.first_index = b.first;
            a.index_count = b.count;
        }
    }
    for (U32 i = 0; i < p.nodes; i++) {
        auto &a = m.nodes[i];
        Node b;
        if constexpr (save) {
            std::copy_n(a.entries, 4, b.entries);
            std::copy_n(a.center, 2, b.center);
            b.extent = a.half_extent;
            b.depth = a.depth;
        }
        if (!block<save>(f, &b))
            return false;
        if constexpr (!save) {
            a.index = i;
            std::copy_n(b.entries, 4, a.entries);
            std::copy_n(b.center, 2, a.center);
            a.half_extent = b.extent;
            a.depth = b.depth;
            a.reached = true;
        }
    }
    if (!block<save>(f, m.indices.data(), p.indices) || !block<save>(f, c.support_faces.data(), p.faces))
        return false;
    if (!route<save>(f, c, laps, direction, skip))
        return false;
    if constexpr (!save) {
        if (fgetc(f) != EOF || ferror(f))
            return false;
        for (auto id : m.indices)
            if (id >= p.polys)
                return false;
        m.valid = true;
        auto w = build_track_contact_world(std::move(m));
        c.world = std::move(w);
        if (!c.world.valid)
            return false;
    }
    return true;
}
} // namespace square
