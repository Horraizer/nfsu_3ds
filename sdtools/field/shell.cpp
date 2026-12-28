// Vehicle visibility in object coordinates, only for the rigid opaque shell.
// Windows, lamps, effects, suspension and wheels are never occluders.
#include <bits/stdc++.h>
using namespace std;
using U = uint32_t;
struct Group {
    U first, n, tex, tag;
};
struct V {
    int16_t x, y, z, a, uv[4];
    U c;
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
constexpr int W = 480, H = 256, K = 19;
float depth[H * W];
int front[H * W];
int main(int argc, char **argv) {
    int racers = argc > 1 ? stoi(argv[1]) : 4;
    if (racers < 1 || racers > 4)
        return 1;
    ifstream f("romfs/cars.bin", ios::binary);
    auto h = read<U>(f, 2);
    for (unsigned t = 0; t < h[1]; t++) {
        auto tex = read<U>(f, 3);
        f.seekg(2 * tex[0] * tex[1], ios::cur);
    }
    vector<uint16_t> out;
    vector<U> spans;
    auto emit = [&](int m, const auto &b, const auto &v, const auto &idx) {
        U inputFaces = 0;
        for (const auto &group : b)
            inputFaces += group.n / 3;
        vector<Point> points(v.size());
        for (int angle = 0; angle < K; angle++) {
            vector<uint8_t> seen(idx.size() / 3);
            // Preserve the complete ring of 30 degree fallback sectors. Provide
            // tighter bins covering +/-28 degrees behind the vehicle for the chase
            // camera, with overlapping edges. The camera cone still covers all yaw.
            bool close = angle >= 12;
            for (float da : {-.59f, -.30f, 0.f, .30f, .59f})
                for (float pitch : {0.025f, .17f, .35f})
                    for (float dist : {4.15f, 17.f}) {
                        float a =
                            close ? (angle - 15 + da) * (.13962634f) : (angle + da) * (6.2831853f / 12);
                        float x = sin(a), y = -cos(a);
                        float st = sin(pitch), ct = cos(pitch);
                        fill_n(front, H * W, -1);
                        fill_n(depth, H * W, 0.f);
                        for (int j = 0; j < int(v.size()); j++) {
                            float px = v[j].x / 2048.f, py = v[j].y / 2048.f, pz = v[j].z / 2048.f - .53f;
                            float horizontal = px * x + py * y, d = dist - horizontal * ct - pz * st;
                            float w = 1.f / max(.01f, d), s = dist * 72 * w;
                            points[j] = {W * .5f + (py * x - px * y) * s,
                                         H * .5f + (horizontal * st - pz * ct) * s, w};
                        }
                        for (auto &g : b) {
                            if (g.tex >= 1024 || g.tag % 16)
                                continue;
                            constexpr bool opaque = true;
                            for (U q = g.first; q < g.first + g.n; q += 3) {
                                U id = q / 3;
                                Point p[3] = {points[idx[q]], points[idx[q + 1]], points[idx[q + 2]]};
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

                        for (int i : front)
                            if (i >= 0)
                                seen[i] = 1;
                    }
            int total = 0;
            for (auto &g : b) {
                U start = out.size();
                if (g.tex < 1024 && !(g.tag % 16)) {
                    for (U q = g.first; q < g.first + g.n; q += 3)
                        if (seen[q / 3])
                            out.insert(out.end(), idx.begin() + q, idx.begin() + q + 3);
                    U n = out.size() - start;
                    spans.push_back(start);
                    spans.push_back(n);
                    total += n / 3;
                } else {
                    spans.push_back(~0u);
                    spans.push_back(g.n);
                    total += g.n / 3;
                }
            }
            if (angle == 0 || angle == 15)
                cout << m << " angle " << angle << " from " << inputFaces << " to " << total << endl;
        }
    };
    for (int m = 0; m < racers; m++) {
        auto head = read<U>(f, 3);
        f.seekg(48, ios::cur);
        auto b = read<Group>(f, head[2]);
        auto v = read<V>(f, head[0]);
        auto idx = read<uint16_t>(f, head[1]);
        emit(m, b, v, idx);
    }
    // Reduced meshes have their own vertex indices and material boundaries.
    // Never reuse an opaque triangle span from a different level of detail.
    ifstream lod("romfs/reduced.bin", ios::binary);
    auto tag = read<U>(lod, 2);
    if (tag[0] != 0x33444f4c || tag[1] < racers - 1 || tag[1] > 25)
        return 2;
    for (int m = 1; m < racers; m++) {
        auto head = read<U>(lod, 2);
        auto v = read<V>(lod, head[0]);
        auto idx = read<uint16_t>(lod, head[1]);
        U base = 0;
        for (int level = 0; level < 2; level++) {
            auto pair = read<U>(lod, 2);
            auto b = read<Group>(lod, pair[1]);
            for (auto &g : b)
                g.first += base;
            emit(4 + (m - 1) * 2 + level, b, v, idx);
            base += pair[0];
        }
        if (base != idx.size())
            return 3;
    }
    ofstream r("romfs/shell.bin", ios::binary);
    U hdr[] = {0x33564853, K, U(spans.size() / 2), U(out.size())};
    r.write((char *)hdr, 16);
    r.write((char *)spans.data(), spans.size() * 4);
    r.write((char *)out.data(), out.size() * 2);
    cout << "stream indices " << out.size() << endl;
    r.close();
    return !r;
}
