#pragma once
#include "mesh.h"

namespace olympic {
struct Point {
    float x, y, w;
};
constexpr int W = 480, H = 256;
inline float depth[H * W];
inline int front[H * W];

// The forward, turning and floor passes use the same perspective raster.
// Opaque triangles write nearest depth and ID. A silhouette or floor only
// tests depth, with a small tolerance chosen by its calling pass. A triangle
// crossing the near plane is retained but never treated as an occluder.
struct Eye {
    float cx, cy, cz, fx, fy;
    bool raster(const vector<Vertex> &v, const vector<uint16_t> &idx, U bank, U q, bool opaque,
                float slack) const {
        const U id = q / 3;
        Point p[3];
        float lo = 1e6f;
        for (int i = 0; i < 3; i++) {
            const auto &vert = v[bank + idx[q + i]];
            float x = vert.x / 32.f - cx, y = vert.y / 32.f - cy, w = x * fx + y * fy;
            lo = min(lo, w);
            if (w < 1.f) break;
            float z = 1.f / w;
            p[i] = {W * .5f + 160 * (x * fy - y * fx) * z, H * .5f - 160 * (vert.z / 32.f - cz) * z, z};
        }
        if (lo < 1) return true;
        int x0 = max(0, int(ceilf(min({p[0].x, p[1].x, p[2].x}))));
        int x1 = min(W - 1, int(floorf(max({p[0].x, p[1].x, p[2].x}))));
        int y0 = max(0, int(ceilf(min({p[0].y, p[1].y, p[2].y}))));
        int y1 = min(H - 1, int(floorf(max({p[0].y, p[1].y, p[2].y}))));
        if (x0 > x1 || y0 > y1) return false;
        float ax = p[1].x - p[0].x, ay = p[1].y - p[0].y, bx = p[2].x - p[0].x, by = p[2].y - p[0].y,
              det = ax * by - bx * ay;
        if (fabs(det) < 1e-6f) return false;
        float inv = 1.f / det;
        ax *= inv;
        ay *= inv;
        bx *= inv;
        by *= inv;
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) {
                float l = (x - p[0].x) * by - (y - p[0].y) * bx,
                      k = (y - p[0].y) * ax - (x - p[0].x) * ay;
                if (l < 0 || k < 0 || l + k > 1) continue;
                float z = p[0].w + l * (p[1].w - p[0].w) + k * (p[2].w - p[0].w);
                int at = y * W + x;
                if (opaque) {
                    if (z > depth[at]) {
                        depth[at] = z;
                        front[at] = id;
                    }
                } else if (z * slack >= depth[at])
                    return true;
            }

        return false;
    }
};
} // namespace olympic
