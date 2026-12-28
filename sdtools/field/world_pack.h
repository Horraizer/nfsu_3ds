#pragma once
#include "nfsu/race_session.h"
#include "nfsu/intro_ai.h"
#include "route_pack.h"
namespace nfsu {
// File format for the owner's preloaded free-drive props. This uses the
// existing world adapter so the runtime contact queue is unchanged.
struct RaceWorldContactProbe {
    static unsigned tail(const RaceSession &s) { return s.traffic_scene_tail_; }
    static float end(const RaceSession &s) { return s.road_scene_end_; }
    template <bool save, class T> static bool hull(FILE *f, T &h) {
        using namespace square;
        if (!sequence<save>(f, h.points, 256))
            return false;
        U32 n = h.neighbors.size();
        if (!block<save>(f, &n) || n > 256)
            return false;
        if constexpr (!save)
            h.neighbors.resize(n);
        for (auto &a : h.neighbors)
            if (!sequence<save>(f, a, 256))
                return false;
        return true;
    }
    template <bool save> static bool scenery(FILE *f, VehicleTrackCourse &c) {
        using namespace square;
        U32 n = c.world_objects.size();
        if (!block<save>(f, &n) || n > 256)
            return false;
        if constexpr (!save)
            c.world_objects.resize(n);
        for (auto &a : c.world_objects) {
            if (!block<save>(f, &a.type) || !block<save>(f, &a.name) || !block<save>(f, &a.shape) ||
                !block<save>(f, &a.model) || !block<save>(f, &a.transform) || !hull<save>(f, a.hull) ||
                !block<save>(f, &a.fixed_collision) || !block<save>(f, &a.default_shape))
                return false;
        }
        return true;
    }
    template <bool save> static bool props(FILE *f, RaceProps &p) {
        using namespace square;
        U32 n = p.objects_.size();
        if (!block<save>(f, &n) || n > 512)
            return false;
        if constexpr (!save)
            p.objects_.resize(n);
        size_t biggest = 0;
        for (auto &a : p.objects_) {
            auto &state = a.state;
            if (!block<save>(f, &a.section) || !block<save>(f, &a.instance) ||
                !block<save>(f, &a.model) || !block<save>(f, &a.sound_material) ||
                !block<save>(f, &a.spec) || !block<save>(f, &a.placement_bounds) ||
                !block<save>(f, &a.box.low) || !block<save>(f, &a.box.high) || !hull<save>(f, a.box) ||
                !block<save>(f, &a.mesh_to_body) || !block<save>(f, &a.mirrored) ||
                !block<save>(f, &a.bounds) || !block<save>(f, &a.proxy_id) ||
                !block<save>(f, &a.lifetime) || !block<save>(f, &a.impact) ||
                !block<save>(f, &a.sphere_radius) || !block<save>(f, &a.reclamation_exempt) ||
                !block<save>(f, &state.rigid_body) || !block<save>(f, &state.position) ||
                !block<save>(f, &state.orientation))
                return false;
            if constexpr (!save) {
                a.body_id = a.proxy_id;
                a.points = a.box.points;
                state.rigid_orientation = state.orientation;
                state.rigid_body_ready = true;
                state.alternate_yaw_active = false;
                a.ground_contacts.reserve(a.points.size());
                biggest = std::max(biggest, a.points.size());
                p.widest_proxy_ =
                    std::max(p.widest_proxy_, a.placement_bounds[2] - a.placement_bounds[0]);
            }
        }
        if constexpr (!save) {
            p.size_terrain_buffers(biggest);
            p.proxy_order_.resize(n);
        }
        for (auto &id : p.proxy_order_) {
            U32 j = id;
            if (!block<save>(f, &j) || j >= n)
                return false;
            if constexpr (!save)
                id = j;
        }
        return true;
    }
};
} // namespace nfsu
