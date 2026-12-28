// Cull ground tiles behind static opaque structures, only along the main line.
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
    auto off = read<U>(table, h[2] + 1);
    auto ids = read<U>(table, sh[3]);

    ifstream pf("romfs/paving.bin", ios::binary);
    auto head = read<U>(pf, 3);
    if (head[0] != 0x31564150) return 1;
    auto parents = read<U>(pf, head[1]);
    for (U i = 0; i < head[2]; i++) {
        auto t = read<U>(pf, 4);
        pf.seekg(t[1] * t[2] * 2, ios::cur);
    }
    pf.seekg(128 * 256 * 8, ios::cur);
    auto lengths = read<U>(pf, 2);
    auto tiles = read<Batch>(pf, lengths[0]);
    auto order = read<uint16_t>(pf, lengths[1]);
    if (tiles.size() > 6000) return 2;
    vector<uint8_t> floorIndex(idx.size());
    for (auto parent : parents)
        fill_n(floorIndex.begin() + b[parent].first, b[parent].n, 1);
    int N = h[2];
    ifstream fw("romfs/view.bin", ios::binary);
    auto header = read<U>(fw, 5);
    if (header[1] != h[2]) return 3;
    auto points = read<Aim>(fw, N);
    vector<vector<uint8_t>> view(N, vector<uint8_t>(tiles.size()));
    for (int j = 0; j < N; j++) {
        auto m = points[j];
        float fx = m.dx, fy = m.dy;
        auto &seen = view[j];
        for (float shift : {0.f, 4.5f, -4.5f, 9.f, -9.f}) {
            const float cx = m.x + fy * shift - fx * 5, cy = m.y - fx * shift - fy * 5,
                        cz = m.z + (shift == 0 ? 1.8f : 3.6f);
            fill_n(depth, H * W, 0.f);
            // Never use a foreground edge as a blocker for the whole corridor.
            // Only opaque scenery contributes. Surfaces and cutouts never do.
            for (U n = 0; n < off[j + 1] - off[j] + tiles.size(); ++n) {
                bool opaque = n < off[j + 1] - off[j];
                U id = opaque ? ids[off[j] + n] : n - (off[j + 1] - off[j]);
                const auto &g = opaque ? b.at(id) : tiles.at(id);
                if (opaque && (g.tex >= 1024 || floorIndex[g.first])) continue;
                if (!opaque && seen[id]) continue;
                float d = fx * (g.x - cx) + fy * (g.y - cy);
                if (d < .1f - g.r || fabs((g.x - cx) * fy - (g.y - cy) * fx) > d * 1.52f + 2 * g.r)
                    continue;
                if (opaque && d - g.r < 18) continue;
                const auto &ib = opaque ? idx : order;
                for (U q = g.first; q < g.first + g.n; q += 3) {
                    if (!opaque && seen[id]) break;
                    if (Eye{cx, cy, cz, fx, fy}.raster(v, ib, g.bank, q, opaque, 1.10f) && !opaque)
                        seen[id] = 1;
                }
            }
        }
    }
    // Select whole tiles. Preserve submitted order, nearby projection inputs
    // and long straightaways. Fallback cameras still use the full tile list.
    vector<U> offsets;
    vector<uint16_t> packed;
    for (int j = 0; j < N; j++) {
        offsets.push_back(packed.size());
        auto m = points[j];
        for (U k = 0; k < tiles.size(); k++) {
            auto &tile = tiles[k];
            float gap = hypotf(tile.x - m.x, tile.y - m.y) - tile.r;
            if (gap > 860) continue;
            bool keep = gap < 98;
            for (int s = -2; !keep && s <= 2; ++s)
                keep = view[(j + s + N) % N][k];
            if (keep) packed.push_back(k);
        }
    }
    offsets.push_back(packed.size());
    ofstream out("romfs/floors.bin", ios::binary);
    dump(out, vector<U>{0x314f4c46, U(N), U(tiles.size()), U(packed.size())});
    dump(out, offsets);
    dump(out, packed);
    cout << N << " locations x " << tiles.size() << " tiles -> " << packed.size() << " references"
         << endl;
    out.close();
    return !out;
}
