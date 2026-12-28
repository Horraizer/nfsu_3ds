// Offline visibility for turns and side roads. Start at the same wide candidates.
// Never change the road physics, the authored station list or the draw distances.
#include <bits/stdc++.h>
using namespace std;
using U = uint32_t;
struct Batch {
    U first, n, tex, bank;
    float x, y, z, r;
};
struct Way {
    float x, y, z, s;
};
struct Vertex {
    int16_t x, y, z, pad, uv[2];
    unsigned rgba;
};
struct Span {
    U start, n;
};
struct Aim {
    float x, y, z, dx, dy;
};
struct Point {
    float x, y, w;
};
template <class T> vector<T> read(ifstream &f, int n) {
    vector<T> a(n);
    f.read((char *)a.data(), sizeof(T) * n);
    if (!f)
        throw runtime_error("input");
    return a;
}
template <class T> void dump(ofstream &f, const vector<T> &v) {
    f.write((const char *)v.data(), v.size() * sizeof(T));
}
constexpr int W = 480, H = 256;
struct Snap {
    float station;
    U first, count;
};
int main(int argc, char **argv) {
    if (argc != 2)
        return 2;
    string key = argv[1];
    float unit = 16;
    ifstream cfg("track" + key + "/origin.txt");
    float x, y;
    cfg >> x >> y >> unit;
    ifstream f("worlds/" + key + "/square.bin", ios::binary);
    auto h = read<U>(f, 8);
    auto path = read<Way>(f, h[1]);
    auto stations = read<Snap>(f, h[2]);
    auto b = read<Batch>(f, h[3]);
    f.seekg(4 * h[4], ios::cur);
    auto list = read<U>(f, h[5]);
    auto v = read<Vertex>(f, h[6]);
    auto idx = read<uint16_t>(f, h[7]);
    int stride = read<U>(f, 1)[0] > 1024 ? 2048 : 1024;
    int N = stations.size(), route = N;
    vector<U> off;
    vector<Aim> points;
    for (auto st : stations) {
        off.push_back(st.first);
        auto it = lower_bound(path.begin(), path.end(), st.station,
                              [](Way w, float at) { return w.s < at; });
        if (it == path.end() ||
            (it != path.begin() && it->s - st.station > st.station - (it - 1)->s))
            --it;
        auto a = path[max(0, int(it - path.begin()) - 2)],
             z = path[min(int(path.size() - 1), int(it - path.begin()) + 2)];
        auto dx = z.x - a.x, dy = z.y - a.y;
        float length = max(.001f, hypotf(dx, dy));
        points.push_back({it->x, it->y, it->z, dx / length, dy / length});
    }
    off.push_back(h[5]);
    auto &ids = list;
    for (auto &g : b)
        if (g.first + g.n > idx.size() || g.n % 3 || g.first % 3)
            return 6;
    for (auto id : ids)
        if (id >= b.size())
            return 7;
    vector<vector<uint8_t>> view(N, vector<uint8_t>(idx.size() / 3));
#pragma omp parallel for schedule(dynamic)
    for (int j = 0; j < N; j++) {
        vector<int> front(H * W);
        vector<float> depth(H * W);
        auto m = points[j];
        auto &seen = view[j];
        for (int side = 0; side < 4; side++) {
            float fx = side == 0 ? m.dx : side == 1 ? m.dy : side == 2 ? -m.dx : -m.dy;
            float fy = side == 0 ? m.dy : side == 1 ? -m.dx : side == 2 ? -m.dy : m.dx;
            for (float shift : {0.f, 8.f, -8.f}) {
                const float cx = m.x + fy * shift, cy = m.y - fx * shift,
                            cz = m.z + (shift == 0 ? 1.65f : 3.0f);
                fill_n(front.data(), H * W, -1);
                fill_n(depth.data(), H * W, 0.f);
                for (U n = off[j]; n < off[j + 1]; ++n) {
                    auto &g = b.at(ids[n]);
                    float d = fx * (g.x - cx) + fy * (g.y - cy);
                    if (d < .1f - g.r ||
                        fabs((g.x - cx) * fy - (g.y - cy) * fx) > d * 1.51f + 2 * g.r)
                        continue;
                    bool opaque = g.tex < stride;
                    for (U q = g.first; q < g.first + g.n; q += 3) {
                        U id = q / 3;
                        if (!opaque && seen[id])
                            continue;
                        Point p[3];
                        float lo = 1e6f;
                        for (int i = 0; i < 3; i++) {
                            const auto &vert = v[g.bank + idx[q + i]];
                            float x = vert.x / unit - cx, y = vert.y / unit - cy,
                                  w = x * fx + y * fy;
                            lo = min(lo, w);
                            if (w < 1.f)
                                break;
                            float z = 1.f / w;
                            p[i] = {W * .5f + 160 * (x * fy - y * fx) * z,
                                    H * .5f - 160 * (vert.z / unit - cz) * z, z};
                        }
                        if (lo < 1) {
                            seen[id] = 1;
                            continue;
                        }
                        int x0 = max(0, int(ceilf(min({p[0].x, p[1].x, p[2].x}))));
                        int x1 = min(W - 1, int(floorf(max({p[0].x, p[1].x, p[2].x}))));
                        int y0 = max(0, int(ceilf(min({p[0].y, p[1].y, p[2].y}))));
                        int y1 = min(H - 1, int(floorf(max({p[0].y, p[1].y, p[2].y}))));
                        if (x0 > x1 || y0 > y1)
                            continue;
                        float ax = p[1].x - p[0].x, ay = p[1].y - p[0].y, bx = p[2].x - p[0].x,
                              by = p[2].y - p[0].y, det = ax * by - bx * ay;
                        if (fabs(det) < 1e-6f)
                            continue;
                        float inv = 1.f / det;
                        ax *= inv;
                        ay *= inv;
                        bx *= inv;
                        by *= inv;
                        for (int y = y0; y <= y1 && (opaque || !seen[id]); y++)
                            for (int x = x0; x <= x1; x++) {
                                float l = (x - p[0].x) * by - (y - p[0].y) * bx,
                                      k = (y - p[0].y) * ax - (x - p[0].x) * ay;
                                if (l < 0 || k < 0 || l + k > 1)
                                    continue;
                                float z = p[0].w + l * (p[1].w - p[0].w) + k * (p[2].w - p[0].w);
                                int at = y * W + x;
                                if (opaque) {
                                    if (z > depth[at]) {
                                        depth[at] = z;
                                        front[at] = id;
                                    }
                                } else if (z * 1.012f >= depth[at]) {
                                    seen[id] = 1;
                                    break;
                                }
                            }
                    }
                }
                for (auto id : front)
                    if (id >= 0)
                        seen[id] = 1;
                // Tiny faces, cables and lamp housings can miss every pixel center.
                // Discard only when the expanded rectangle is covered by nearer solids.
                for (U n = off[j]; n < off[j + 1]; ++n) {
                    const auto &g = b[ids[n]];
                    float d = fx * (g.x - cx) + fy * (g.y - cy);
                    if (d < .1f - g.r ||
                        fabs((g.x - cx) * fy - (g.y - cy) * fx) > d * 1.51f + 2 * g.r ||
                        g.tex >= stride * 2)
                        continue;
                    for (U q = g.first; q < g.first + g.n; q += 3) {
                        U id = q / 3;
                        if (seen[id])
                            continue;
                        float lx = W, ly = H, hx = 0, hy = 0, frontZ = 0;
                        for (int i = 0; i < 3; i++) {
                            auto &vert = v[g.bank + idx[q + i]];
                            float x = vert.x / unit - cx, y = vert.y / unit - cy,
                                  w = x * fx + y * fy;
                            if (w < 1) {
                                seen[id] = 1;
                                break;
                            }
                            float z = 1.f / w;
                            float a = W * .5f + 160 * (x * fy - y * fx) * z,
                                  c = H * .5f - 160 * (vert.z / unit - cz) * z;
                            lx = min(lx, a);
                            hx = max(hx, a);
                            ly = min(ly, c);
                            hy = max(hy, c);
                            frontZ = max(frontZ, z);
                        }
                        if (seen[id] || hx <= 0 || hy <= 0 || lx >= W || ly >= H)
                            continue;
                        int x0 = max(0, int(lx) - 1), x1 = min(W - 1, int(hx) + 2);
                        int y0 = max(0, int(ly) - 1), y1 = min(H - 1, int(hy) + 2);
                        for (int y = y0; y <= y1 && !seen[id]; y++)
                            for (int x = x0; x <= x1; x++)
                                if (depth[y * W + x] <= frontZ * 1.025f) {
                                    seen[id] = 1;
                                    break;
                                }
                    }
                }
            }
        }
    }

    vector<unsigned char> keep(idx.size() / 3, 0);
    vector<U> offsets;
    vector<unsigned char> masks;
    size_t old = 0, now = 0;
    for (int j = 0; j < N; j++) {
        auto m = points[j];
        offsets.push_back(masks.size());
        vector<int> near;
        for (int k = -2; k <= 2; k++)
            if (j + k >= 0 && j + k < route)
                near.push_back(j + k);
        for (int a = 0; a < N; a++) {
            auto t = points[a];
            if (hypotf(m.x - t.x, m.y - t.y) < (j < route ? 28 : 46) && fabsf(m.z - t.z) < 8)
                near.push_back(a);
        }
        for (U i = off[j]; i < off[j + 1]; i++) {
            auto &g = b.at(ids[i]);
            old += g.n / 3;
            float d = hypotf(g.x - m.x, g.y - m.y) - g.r;
            if (d < 57 || g.tex >= stride * 2) {
                fill_n(keep.data() + g.first / 3, g.n / 3, 1);
                masks.push_back(0);
                now += g.n / 3;
                continue;
            }
            vector<uint8_t> bits((g.n / 3 + 7) / 8);
            U n = 0;
            for (U q = g.first; q < g.first + g.n; q += 3) {
                // Skyline geometry becomes visible between buildings on steep ramps.
                bool visible = false;
                for (int k = 0; k < 3; k++)
                    visible |= v[g.bank + idx[q + k]].z / unit > m.z + 16;
                for (int a : near)
                    if (view[a][q / 3]) {
                        visible = true;
                        break;
                    }
                if (visible) {
                    keep[q / 3] = 1;
                    U k = (q - g.first) / 3;
                    bits[k / 8] |= 1u << (k % 8);
                    n++;
                }
            }
            if (n * 3 >= g.n * .7f) {
                n = g.n / 3;
                fill_n(keep.data() + g.first / 3, g.n / 3, 1);
            }
            now += n;
            if (!n)
                masks.push_back(1);
            else if (n * 3 == g.n)
                masks.push_back(0);
            else {
                masks.push_back(2);
                masks.insert(masks.end(), bits.begin(), bits.end());
            }
        }
    }
    ofstream save("track" + key + "/keep.bin", ios::binary);
    dump(save, keep);
    cout << "keep " << count(keep.begin(), keep.end(), 1) << " of " << keep.size() << endl;
    offsets.push_back(masks.size());
    ofstream out("romfs/sight/" + key + ".bin", ios::binary);
    dump(out, vector<U>{0x314e5254, U(N), U(ids.size()), U(masks.size())});
    dump(out, points);
    dump(out, offsets);
    dump(out, masks);
    cout << "wide " << old << " -> " << now << " mask bytes " << masks.size() << endl;
    return !out;
}
