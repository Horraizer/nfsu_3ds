// Split large material groups and bake candidate lists for forward and wide views.
#include "mesh.h"
using namespace std;
using namespace olympic;
using V = Way;
int main(int argc, char **argv) {
    bool wide = argc == 2 && string(argv[1]) == "wide";
    ifstream f("square.bin", ios::binary);
    auto h = read<U>(f, 8);
    auto path = read<V>(f, h[1]);
    auto snaps = read<Snap>(f, h[2]);
    auto b = read<Batch>(f, h[3]);
    f.seekg(4 * (h[4] + h[5]), ios::cur);
    auto v = read<Vertex>(f, h[6]);
    auto idx = read<uint16_t>(f, h[7]);
    ifstream tags("materials.txt");
    string line;
    vector<U> ids;
    for (U i = 0; i < b.size(); ++i) {
        if (!getline(tags, line)) return 2;
        if (line.find(" track group ") != string::npos) ids.push_back(i);
    }
    // Every edition contributes a different number of world batches.
    // The same opening car accounts for the other 75 draw groups.
    if (ids.empty() || ids.size() + 75 != b.size() || getline(tags, line)) return 3;
    // Split large batches into local ranges. Original index order is preserved.
    // A block at the far end of a row of buildings no longer keeps the whole row.
    vector<U> pieces;
    for (auto ix : ids) {
        auto a = b[ix];
        if (a.r < 13 || a.n < 84) {
            pieces.push_back(ix);
            continue;
        }
        for (unsigned first = a.first; first < a.first + a.n;) {
            unsigned count = min(72u, a.first + a.n - first);
            if (a.first + a.n - first < 105) count = a.first + a.n - first;
            Batch tile = a;
            tile.first = first;
            tile.n = count;
            float x = 0, y = 0, z = 0;
            for (U i = 0; i < count; i++) {
                auto &p = v[a.bank + idx[first + i]];
                x += p.x;
                y += p.y;
                z += p.z;
            }
            tile.x = x / (32 * count);
            tile.y = y / (32 * count);
            tile.z = z / (32 * count);
            tile.r = 0;
            for (U i = 0; i < count; i++) {
                auto &p = v[a.bank + idx[first + i]];
                float dx = p.x / 32.f - tile.x, dy = p.y / 32.f - tile.y, dz = p.z / 32.f - tile.z;
                tile.r = max(tile.r, dx * dx + dy * dy + dz * dz);
            }
            tile.r = sqrt(tile.r) + .01f;
            pieces.push_back(b.size());
            b.push_back(tile);
            first += count;
        }
    }
    ids.swap(pieces);
    sort(ids.begin(), ids.end(), [&](U i, U j) {
        auto &a = b[i];
        auto &c = b[j];
        if (a.tex / 1024 != c.tex / 1024) return a.tex < c.tex;
        if (a.bank != c.bank && a.tex < 2048) return a.bank < c.bank;
        if (a.tex != c.tex) return a.tex < c.tex;
        return i < j;
    });
    constexpr int W = 192, H = 112;
    const int route = snaps.size();
    vector<V> sideRoad;
    if (wide) {
        ifstream in("shoulders.dat", ios::binary);
        auto n = read<U>(in, 1);
        if (n[0] > 512) return 5;
        sideRoad = read<V>(in, n[0]);
    }
    int N = route + int(sideRoad.size());
    vector<vector<unsigned char>> vis(N, vector<unsigned char>(b.size()));
    vector<int> at;
    for (int j = 0; j < N; j++) {
        int k = j >= route ? 0 : lower_bound(path.begin(), path.end(), snaps[j].s, [](V p, float s) {
                                     return p.s < s;
                                 }) - path.begin();
        at.push_back(k);
        V m = path.at(k), d = path[(k + 7) % path.size()],
          e = path[(k + path.size() - 6) % path.size()];
        float r = hypot(d.x - e.x, d.y - e.y), fx = (d.x - e.x) / r, fy = (d.y - e.y) / r;
        if (j >= route) {
            m = sideRoad[j - route];
            fx = 1;
            fy = 0;
        }
        const float tx = fx, ty = fy;
        for (int side = 0; side < (wide ? 4 : 1); side++) {
            fx = side == 0 ? tx : side == 1 ? ty : side == 2 ? -tx : -ty;
            fy = side == 0 ? ty : side == 1 ? -tx : side == 2 ? -ty : tx;
            for (float shift : {0.f, 5.7f, -5.7f}) {
                float cx = m.x + fy * shift, cy = m.y - fx * shift,
                      cz = m.z + (shift == 0 ? 1.55f : 2.6f);
                float zbuf[W * H]{};
                int idbuf[W * H];
                fill_n(idbuf, W * H, -1);
                for (auto ix : ids) {
                    auto &a = b[ix];
                    float x = a.x - cx, y = a.y - cy, z = x * fx + y * fy;
                    if (z < .5f - a.r || z > 440 + a.r ||
                        fabs(x * fy - y * fx) > 1.14f * z + 1.6f * a.r)
                        continue;
                    if (a.tex >= 1024) continue;
                    auto *p = v.data() + a.bank;
                    for (U q = a.first; q < a.first + a.n; q += 3) {
                        float xx[3], yy[3], ww[3];
                        bool valid = true;
                        for (U t = 0; t < 3; ++t) {
                            auto &o = p[idx[q + t]];
                            float x = o.x / 32.f - cx, y = o.y / 32.f - cy, h = x * fx + y * fy;
                            if (h <= 1.f) {
                                valid = false;
                                break;
                            }
                            ww[t] = 1.f / h;
                            xx[t] = W * .5f + 86.f * (x * fy - y * fx) * ww[t];
                            yy[t] = H * .5f - 86.f * (o.z / 32.f - cz) * ww[t];
                        }
                        if (!valid) continue;
                        int left = max(0, int(ceilf(min({xx[0], xx[1], xx[2]})))),
                            right = min(W - 1, int(floorf(max({xx[0], xx[1], xx[2]}))));
                        if (right < left) continue;
                        int top = max(0, int(ceilf(min({yy[0], yy[1], yy[2]})))),
                            bottom = min(H - 1, int(floorf(max({yy[0], yy[1], yy[2]}))));
                        if (bottom < top) continue;
                        float ax = xx[1] - xx[0], ay = yy[1] - yy[0], bx = xx[2] - xx[0],
                              by = yy[2] - yy[0], det = ax * by - bx * ay;
                        if (fabsf(det) < .0001f) continue;
                        ax /= det;
                        ay /= det;
                        bx /= det;
                        by /= det;
                        for (int u = top; u <= bottom; ++u)
                            for (int t = left; t <= right; ++t) {
                                float l = (t - xx[0]) * by - (u - yy[0]) * bx,
                                      k = (u - yy[0]) * ax - (t - xx[0]) * ay;
                                if (l < 0 || k < 0 || l + k > 1) continue;
                                float p = ww[0] + l * (ww[1] - ww[0]) + k * (ww[2] - ww[0]);
                                int m = u * W + t;
                                if (p > zbuf[m]) {
                                    zbuf[m] = p;
                                    idbuf[m] = ix;
                                }
                            }
                    }
                }
                for (int i : idbuf)
                    if (i >= 0) vis[j][i] = 1;
                // Keep cutouts and emissive layers unless every pixel under their bounds
                // has a closer opaque occluder. Conservatively keep large bounds.
                for (auto ix : ids) {
                    auto &a = b[ix];
                    if (!a.tex || a.tex < 1024 || vis[j][ix]) continue;
                    float x = a.x - cx, y = a.y - cy, z = x * fx + y * fy;
                    if (z < 1 - a.r || z > 440 + a.r || fabs(x * fy - y * fx) > 1.1f * z + 1.65f * a.r)
                        continue;
                    if (a.r < max(0.f, (z - 85) * .028f)) continue;
                    if (z < 55 + a.r || a.r > .14f * z) {
                        vis[j][ix] = 1;
                        continue;
                    }
                    int u = W / 2 + int(86 * (x * fy - y * fx) / z),
                        w = H / 2 - int(86 * (a.z - cz) / z);
                    int radius = 2 + int(123 * a.r / (z - a.r));
                    float near = 1.f / (z - a.r - 2);
                    for (int jx = max(0, w - radius); jx <= min(H - 1, w + radius) && !vis[j][ix]; jx++)
                        for (int k = max(0, u - radius); k <= min(W - 1, u + radius); k++)
                            if (zbuf[jx * W + k] < near) {
                                vis[j][ix] = 1;
                                break;
                            }
                }
            }
        }
    }
    vector<U> out, offset;
    for (int j = 0; j < N; ++j) {
        offset.push_back(out.size());
        auto m = j >= route ? sideRoad[j - route] : path[at[j]];
        for (auto i : ids) {
            auto &a = b[i];
            float d = hypot(m.x - a.x, m.y - a.y) - a.r;
            bool show = d < 72;
            if (d > 435 || a.r < (d - 115.f) * .012f) continue;
            if (j < route) {
                for (int k = -3; k <= 3 && !show; k++)
                    show = vis[(j + route + k) % route][i];
            } else {
                show = show || d < 94 || vis[j][i];
                for (int t = route; t < N && !show; t++) {
                    auto p = sideRoad[t - route];
                    show = vis[t][i] && fabsf(m.x - p.x) < 56 && fabsf(m.y - p.y) < 56;
                }
            }
            if (show) out.push_back(i);
        }
    }
    offset.push_back(out.size());
    if (wide) {
        ofstream result("romfs/wide.bin", ios::binary);
        U header[] = {0x31444e52, U(N), U(out.size()), U(b.size())};
        result.write((char *)header, sizeof header);
        result.write((char *)sideRoad.data(), sideRoad.size() * sizeof(V));
        result.write((char *)offset.data(), offset.size() * 4);
        if (b.size() >= 65536) return 4;
        vector<uint16_t> small(out.begin(), out.end());
        result.write((char *)small.data(), small.size() * 2);
        cout << "wide " << N << " stations " << out.size() << " candidates" << endl;
        result.close();
        return !result;
    }
    ofstream result("romfs/sight.bin", ios::binary);
    U header[] = {0x33534956, h[2], h[3], U(out.size()), U(b.size() - h[3])};
    result.write((char *)header, 20);
    result.write((char *)(b.data() + h[3]), (b.size() - h[3]) * sizeof(Batch));
    result.write((char *)offset.data(), 4 * offset.size());
    result.write((char *)out.data(), 4 * out.size());
    cout << N << " stations " << ids.size() << " meshes " << out.size() << " candidates, first "
         << offset[1] << endl;
    result.close();
    return !result;
}
