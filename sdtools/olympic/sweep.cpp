// Offline visibility for turns and side roads. Start at the same wide candidates.
// Never change the road physics, the authored station list or the draw distances.
#include "raster.h"
using namespace std;
using namespace olympic;
int main() {
    ifstream f("square.bin", ios::binary);
    auto h = read<U>(f, 8);
    auto path = read<Way>(f, h[1]);
    auto stations = read<array<U, 3>>(f, h[2]);
    auto b = read<Batch>(f, h[3]);
    f.seekg(4 * (h[4] + h[5]), ios::cur);
    auto v = read<Vertex>(f, h[6]);
    auto idx = read<uint16_t>(f, h[7]);
    ifstream table("romfs/sight.bin", ios::binary);
    auto sh = read<U>(table, 5);
    auto extra = read<Batch>(table, sh[4]);
    b.insert(b.end(), extra.begin(), extra.end());

    ifstream wide("romfs/wide.bin", ios::binary);
    auto wh = read<U>(wide, 4);
    if (wh[0] != 0x31444e52 || wh[3] != b.size()) return 1;
    int N = wh[1], route = h[2];
    auto sideEyes = read<Way>(wide, N - route);
    auto off = read<U>(wide, N + 1);
    auto ids = read<uint16_t>(wide, wh[2]);
    ifstream fw("romfs/view.bin", ios::binary);
    auto vh = read<U>(fw, 5);
    if (vh[1] != U(route)) return 2;
    auto points = read<Aim>(fw, route);
    for (auto &p : sideEyes)
        points.push_back({p.x, p.y, p.z, 1, 0});
    vector<vector<uint8_t>> view(N, vector<uint8_t>(idx.size() / 3));
    for (int j = 0; j < N; j++) {
        auto m = points[j];
        auto &seen = view[j];
        for (int side = 0; side < 4; side++) {
            float fx = side == 0 ? m.dx : side == 1 ? m.dy : side == 2 ? -m.dx : -m.dy;
            float fy = side == 0 ? m.dy : side == 1 ? -m.dx : side == 2 ? -m.dy : m.dx;
            for (float shift : {0.f, 8.f, -8.f}) {
                const float cx = m.x + fy * shift, cy = m.y - fx * shift,
                            cz = m.z + (shift == 0 ? 1.65f : 3.0f);
                fill_n(front, H * W, -1);
                fill_n(depth, H * W, 0.f);
                for (U n = off[j]; n < off[j + 1]; ++n) {
                    auto &g = b.at(ids[n]);
                    float d = fx * (g.x - cx) + fy * (g.y - cy);
                    if (d < .1f - g.r || fabs((g.x - cx) * fy - (g.y - cy) * fx) > d * 1.51f + 2 * g.r)
                        continue;
                    bool opaque = g.tex < 1024;
                    for (U q = g.first; q < g.first + g.n; q += 3) {
                        U id = q / 3;
                        if (!opaque && seen[id]) continue;
                        if (Eye{cx, cy, cz, fx, fy}.raster(v, idx, g.bank, q, opaque, 1.012f))
                            seen[id] = 1;
                    }
                }
                for (auto id : front)
                    if (id >= 0) seen[id] = 1;
            }
        }
    }

    vector<U> offsets;
    vector<unsigned char> masks;
    size_t old = 0, now = 0;
    for (int j = 0; j < N; j++) {
        auto m = points[j];
        offsets.push_back(masks.size());
        vector<int> near;
        if (j < route)
            for (int k = -2; k <= 2; k++)
                near.push_back((j + route + k) % route);
        for (int a = 0; a < N; a++) {
            auto t = points[a];
            if (hypotf(m.x - t.x, m.y - t.y) < (j < route ? 28 : 46) && fabsf(m.z - t.z) < 8)
                near.push_back(a);
        }
        for (U i = off[j]; i < off[j + 1]; i++) {
            auto &g = b.at(ids[i]);
            old += g.n / 3;
            float d = hypotf(g.x - m.x, g.y - m.y) - g.r;
            if (d < 57 || g.tex >= 2048) {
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
                    visible |= v[g.bank + idx[q + k]].z / 32.f > m.z + 16;
                for (int a : near)
                    if (view[a][q / 3]) {
                        visible = true;
                        break;
                    }
                if (visible) {
                    U k = (q - g.first) / 3;
                    bits[k / 8] |= 1u << (k % 8);
                    n++;
                }
            }
            if (n * 3 >= g.n * .7f) n = g.n / 3;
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
    offsets.push_back(masks.size());
    ofstream out("romfs/turn.bin", ios::binary);
    dump(out, vector<U>{0x314e5254, U(N), U(ids.size()), U(masks.size())});
    dump(out, offsets);
    dump(out, masks);
    cout << "wide " << old << " -> " << now << " mask bytes " << masks.size() << endl;
    out.close();
    return !out;
}
