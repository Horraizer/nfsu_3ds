// Offline conservative forward visibility for the stationary part of the course.
// Never change the road physics, the authored station list or the draw distances.
#include "raster.h"
using namespace std;
using namespace olympic;
struct Span {
    U start, n;
};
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
    int N = h[2];
    vector<Aim> points;
    vector<vector<uint8_t>> view(N, vector<uint8_t>(idx.size() / 3));
    for (int j = 0; j < N; j++) {
        float pos;
        memcpy(&pos, &stations[j][0], 4);
        int k = lower_bound(path.begin(), path.end(), pos, [](Way p, float s) { return p.s < s; }) -
                path.begin();
        auto m = path.at(k), a = path[(k + 7) % path.size()],
             e = path[(k + path.size() - 7) % path.size()];
        float r = hypot(a.x - e.x, a.y - e.y), fx = (a.x - e.x) / r, fy = (a.y - e.y) / r;
        points.push_back({m.x, m.y, m.z, fx, fy});
        auto &seen = view[j];
        for (float shift : {0.f, 7.f, -7.f}) {
            const float cx = m.x + fy * shift - fx * 5, cy = m.y - fx * shift - fy * 5,
                        cz = m.z + (shift == 0 ? 1.6f : 3.0f);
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
                    if (Eye{cx, cy, cz, fx, fy}.raster(v, idx, g.bank, q, opaque, 1.012f)) seen[id] = 1;
                }
            }
            for (auto id : front)
                if (id >= 0) seen[id] = 1;
        }
    }
    vector<Span> spans;
    vector<uint16_t> reduced;
    vector<unsigned char> encoded;
    map<U, U> firstUse;
    map<vector<uint16_t>, U> lists;
    U counts[2] = {}, peak[2] = {};
    for (int j = 0; j < N; j++) {
        Aim m = points[j];
        U orig = 0, newsize = 0;
        for (U i = off[j]; i < off[j + 1]; ++i) {
            auto &g = b[ids[i]];
            orig += g.n;
            auto marker = encoded.size();
            encoded.push_back(0);
            float d = hypot(g.x - m.x, g.y - m.y);
            if (d - g.r < 28 || g.tex >= 2048) {
                spans.push_back({~0u, g.n});
                newsize += g.n;
                continue;
            }
            vector<uint16_t> sub;
            vector<unsigned char> mask((g.n / 3 + 7) / 8);
            for (U q = g.first; q < g.first + g.n; q += 3) {
                bool used = false;
                for (int a = -2; a <= 2 && !used; a++)
                    used = view[(j + a + N) % N][q / 3];
                if (used) {
                    U bi = (q - g.first) / 3;
                    mask[bi / 8] |= 1u << (bi % 8);
                    sub.insert(sub.end(), idx.begin() + q, idx.begin() + q + 3);
                }
            }
            if (sub.size() == g.n) {
                spans.push_back({~0u, g.n});
                newsize += g.n;
                continue;
            }
            if (sub.empty()) {
                encoded[marker] = 1;
                spans.push_back({0, 0});
                continue;
            }
            auto [it, add] = lists.emplace(sub, reduced.size());
            if (add) {
                firstUse.emplace(it->second, i);
                encoded[marker] = 2;
                encoded.insert(encoded.end(), mask.begin(), mask.end());
            } else {
                U prev = firstUse.at(it->second);
                encoded[marker] = 3;
                for (int k = 0; k < 3; k++)
                    encoded.push_back(prev >> (8 * k));
            }
            if (add) reduced.insert(reduced.end(), sub.begin(), sub.end());
            spans.push_back({it->second, U(sub.size())});
            newsize += sub.size();
        }
        counts[0] += orig;
        counts[1] += newsize;
        peak[0] = max(peak[0], orig);
        peak[1] = max(peak[1], newsize);
        if (j == 0) cout << "station 0 candidates " << orig / 3 << " -> " << newsize / 3 << endl;
    }
    cout << "mean " << counts[0] / (3 * N) << " -> " << counts[1] / (3 * N) << " peak " << peak[0] / 3
         << " -> " << peak[1] / 3 << " shared indices " << reduced.size() << endl;
    ofstream out("romfs/view.bin", ios::binary);
    dump(out, vector<U>{0x324c5356, U(N), U(spans.size()), U(reduced.size()), U(encoded.size())});
    dump(out, points);
    dump(out, encoded);
    cout << "mask bytes " << encoded.size() << endl;
    out.close();
    return !out;
}
