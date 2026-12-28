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
    string key = "1";
    float unit = 32;
    ifstream f(argv[1], ios::binary);
    auto h = read<U>(f, 8);
    auto path = read<Way>(f, h[1]);
    auto stations = read<Snap>(f, h[2]);
    auto b = read<Batch>(f, h[3]);
    f.seekg(4 * h[4], ios::cur);
    auto list = read<U>(f, h[5]);
    auto v = read<Vertex>(f, h[6]);
    auto idx = read<uint16_t>(f, h[7]);
    int stride = read<U>(f, 1)[0] > 1024 ? 2048 : 1024;
    ifstream split("romfs/sight.bin", ios::binary);
    auto detail = read<U>(split, 5);
    auto extras = read<Batch>(split, detail[4]);
    b.insert(b.end(), extras.begin(), extras.end());
    ifstream bank("romfs/wide.bin", ios::binary);
    auto wh = read<U>(bank, 4);
    if (wh[3] != b.size())
        return 5;
    auto extra = read<Way>(bank, wh[1] - stations.size());
    auto starts = read<U>(bank, wh[1] + 1);
    auto rows = read<uint16_t>(bank, wh[2]);
    int N = wh[1], route = stations.size();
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
    for (auto eye : extra)
        points.push_back({eye.x, eye.y, eye.z, 1, 0});
    off.push_back(h[5]);
    auto &ids = list;
    for (auto &g : b)
        if (g.first + g.n > idx.size() || g.n % 3 || g.first % 3)
            return 6;
    for (auto id : ids)
        if (id >= b.size())
            return 7;
    vector<unsigned> order;
    vector<char> used(b.size());
    for (auto i : rows)
        used[i] = 1;
    for (unsigned i = 0; i < b.size(); i++)
        if (used[i] && b[i].r > 2)
            order.push_back(i);
    sort(order.begin(), order.end(), [&](unsigned i, unsigned j) {
        return make_tuple(b[i].tex / stride, b[i].bank, b[i].tex, i) <
               make_tuple(b[j].tex / stride, b[j].bank, b[j].tex, j);
    });
    vector<vector<uint8_t>> view(N, vector<uint8_t>(b.size()));
#pragma omp parallel for schedule(dynamic)
    for (int j = 0; j < N; j++) {
        vector<int> front(H * W);
        vector<float> depth(H * W);
        auto m = points[j];
        auto &seen = view[j];
        for (int side = 0; side < 4; side++) {
            float fx = side == 0 ? m.dx : side == 1 ? m.dy : side == 2 ? -m.dx : -m.dy;
            float fy = side == 0 ? m.dy : side == 1 ? -m.dx : side == 2 ? -m.dy : m.dx;
            for (float shift : {0.f, -6.f, 6.f}) {
                const float cx = m.x + fy * shift, cy = m.y - fx * shift,
                            cz = m.z + (shift == 0 ? 1.65f : 3.0f);
                fill_n(front.data(), H * W, -1);
                fill_n(depth.data(), H * W, 0.f);
                for (auto item : order) {
                    auto &g = b.at(item);
                    float d = fx * (g.x - cx) + fy * (g.y - cy);
                    if (d > 1500 + g.r)
                        continue;
                    if (d < .1f - g.r ||
                        fabs((g.x - cx) * fy - (g.y - cy) * fx) > d * 1.51f + 2 * g.r)
                        continue;
                    bool opaque = g.tex < stride;
                    for (U q = g.first; q < g.first + g.n; q += 3) {
                        U id = item;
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
                        if (lo < 1)
                            continue;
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
                                } else if (z < 1.f / 375 && z * 1.012f >= depth[at]) {
                                    seen[id] = 1;
                                    break;
                                }
                            }
                    }
                }
                for (int i = 0; i < H * W; ++i)
                    if (front[i] >= 0 && depth[i] < 1.f / 375)
                        seen[front[i]] = 1;
            }
        }
    }
    vector<uint16_t> groups;
    vector<uint32_t> offsets;
    unsigned most = 0, maxcount = 0;
    for (int j = 0; j < N; j++) {
        auto &m = points[j];
        offsets.push_back(groups.size());
        unsigned count = 0;
        for (auto id : order) {
            auto &g = b[id];
            if (hypotf(g.x - m.x, g.y - m.y) + g.r < 380)
                continue;
            if (g.z + g.r < m.z + 40 || g.r < 6 || g.z < m.z + 20)
                continue;
            bool add = false;
            for (int k = 0; k < N; k++)
                if (view[k][id] && hypotf(points[k].x - m.x, points[k].y - m.y) < 35 &&
                    fabsf(points[k].z - m.z) < 10) {
                    add = true;
                    break;
                }
            if (!add)
                continue;
            groups.push_back(uint16_t(id));
            count += g.n;
        }
        maxcount = max(maxcount, count);
        most = max(most, unsigned(groups.size() - offsets.back()));
    }
    offsets.push_back(groups.size());
    ofstream out("square30.bin", ios::binary);
    dump(out, offsets);
    dump(out, groups);
    cout << key << " sky " << groups.size() << " peak groups " << most << " max indices "
         << maxcount << endl;
    return !out;
}
