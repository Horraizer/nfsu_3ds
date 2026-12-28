// Original SD texture level stays on SD. Only bake the smaller levels.
// Host command: g++ -std=c++17 -O2 bake_mips.cpp -o bake_mips.exe
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace std;
using U = uint32_t;
using H = uint16_t;

template <class T> T get(ifstream &f) {
    T v;
    if (!f.read((char *)&v, sizeof v)) throw runtime_error("truncated input");
    return v;
}
static void check(bool pass) {
    if (!pass) throw runtime_error("invalid track texture layout");
}
struct Pixel {
    float r, g, b, a;
};
struct Image {
    int w, h;
    vector<Pixel> p;
    Image(int x, int y) : w(x), h(y), p(x * y) {}
    Pixel &at(int x, int y) { return p[x + w * y]; }
    const Pixel &at(int x, int y) const { return p[x + w * y]; }
};
static unsigned tile(int x, int y, int w) {
    auto bits = [](int v) { return (v & 1) | ((v & 2) << 1) | ((v & 4) << 2); };
    return ((y / 8) * (w / 8) + x / 8) * 64 + bits(x) + 2 * bits(y);
}
// Box filter in premultiplied space, from unquantized intermediate data.
// Do not accumulate the per-level correction in the next level.
static Image reduce(Image &a) {
    Image b(a.w / 2, a.h / 2);
    for (int y = 0; y < b.h; ++y)
        for (int x = 0; x < b.w; ++x) {
            Pixel v{};
            for (int i = 0; i < 4; ++i) {
                auto c = a.at(2 * x + (i & 1), 2 * y + (i >> 1));
                v.r += c.r * c.a;
                v.g += c.g * c.a;
                v.b += c.b * c.a;
                v.a += c.a;
            }
            if (v.a > 0) {
                v.r /= v.a;
                v.g /= v.a;
                v.b /= v.a;
            }
            v.a *= .25f;
            b.at(x, y) = v;
        }
    return b;
}
static int nib(float x) {
    return clamp(int(x * 15.f + .5f), 0, 15);
}
// Match the fraction passing the game's alpha test, including the linear
// filter between samples and wrap at the texture edge. Count RGBA4 values.
static float coverage(const Image &a, float gain) {
    const int N = 16;
    unsigned n = 0;
    vector<int> alpha;
    alpha.reserve(a.p.size());
    for (auto &c : a.p)
        alpha.push_back(nib(c.a * gain));
    for (int y = 0; y < a.h; ++y)
        for (int x = 0; x < a.w; ++x) {
            int x1 = (x + 1) % a.w, b = y * a.w, d = (y + 1) % a.h * a.w;
            for (int i = 1; i < 2 * N; i += 2) {
                int t = alpha[b + x] * (2 * N - i) + alpha[b + x1] * i;
                int u = alpha[d + x] * (2 * N - i) + alpha[d + x1] * i;
                for (int j = 1; j < 2 * N; j += 2)
                    n += 17 * (t * (2 * N - j) + u * j) > 90 * 4 * N * N;
            }
        }
    return n / float(N * N * a.w * a.h);
}
static float adjust(const Image &a, float target) {
    float best = 1, score = fabs(coverage(a, 1) - target);
    float lo = .38f, hi = 4.f;
    for (int k = 0; k < 13; k++) {
        float mid = (lo + hi) * .5f, cv = coverage(a, mid);
        if (fabs(cv - target) < score) {
            best = mid;
            score = fabs(cv - target);
        }
        if (cv < target)
            lo = mid;
        else
            hi = mid;
    }
    return best;
}
// Keep coherent groups of leaves instead of isolated pinholes. Use this
// only while baking lower levels. The full resolution mask stays intact.
static void canopy(Image &image) {
    auto src = image;
    for (int y = 0; y < src.h; ++y)
        for (int x = 0; x < src.w; ++x) {
            auto &t = image.at(x, y);
            if (!t.a) continue;
            float alpha = 0, count = 0, r = 0, g = 0, b = 0;
            for (int j = -1; j <= 1; ++j)
                for (int i = -1; i <= 1; ++i) {
                    auto c = src.at(clamp(x + i, 0, src.w - 1), clamp(y + j, 0, src.h - 1));
                    float k = (i ? 1 : 2) * (j ? 1 : 2);
                    alpha += k * c.a;
                    count += k;
                    r += c.r * k * c.a;
                    g += c.g * k * c.a;
                    b += c.b * k * c.a;
                }
            t.a = .62f * t.a + .38f * alpha / count;
            t.r = .62f * t.r + .38f * r / alpha;
            t.g = .62f * t.g + .38f * g / alpha;
            t.b = .62f * t.b + .38f * b / alpha;
        }
}
// A wire mesh with half as many, larger diamonds remains readable where
// reducing the original texture would leave a uniform alpha threshold.
static void lattice(Image &a) {
    // Six diagonal repeats per axis. Weight alternate existing strands
    // rather than inventing coverage in originally empty texels.
    for (int y = 0; y < a.h; ++y)
        for (int x = 0; x < a.w; ++x) {
            auto &p = a.at(x, y);
            float up = cosf(6.2831853f * (3.f * (y + x + 1) / a.w - .175f));
            float down = cosf(6.2831853f * (3.f * (y - x) / a.w + .18f));
            p.a *= .48f + .52f * clamp(max(up, down) * 1.22f, 0.f, 1.f);
        }
}
int main() try {
    ifstream src("square.bin", ios::binary);
    auto h = get<array<U, 8>>(src);
    check(h[0] == 0x324c5351);
    src.seekg(16 * h[1] + 12 * h[2], ios::cur);
    vector<U> modes(1024);
    for (U j = 0; j < h[3]; ++j) {
        auto b = get<array<U, 8>>(src);
        check(b[2] < 4096);
        modes[b[2] % 1024] |= 1u << (b[2] / 1024);
    }
    src.seekg(4 * (h[4] + h[5]) + 16 * h[6] + 2 * h[7], ios::cur);
    U count = get<U>(src);
    check(count <= modes.size());
    vector<array<U, 5>> headers;
    vector<H> tail;
    float before = 0, after = 0;
    int levels = 0;
    for (U k = 0; k < count; ++k) {
        U w = get<U>(src), y = get<U>(src), fmt = get<U>(src);
        check(w >= 8 && w <= 128 && y >= 8 && y <= 128);
        if (modes[k] != 2 || fmt != 0 || min(w, y) < 16) {
            src.seekg(w * y * 2, ios::cur);
            continue;
        }
        vector<H> data(w * y);
        check(bool(src.read((char *)data.data(), data.size() * 2)));
        Image a(w, y);
        for (int j = 0; j < a.h; ++j)
            for (int i = 0; i < a.w; ++i) {
                auto v = data[tile(i, j, w)];
                a.at(i, j) = {float(v >> 11) / 31, float((v >> 6) & 31) / 31, float((v >> 1) & 31) / 31,
                              float(v & 1)};
            }
        // Oblique fences minify heavily along the rail but not in height.
        // Retain more detail for masks with a strongly preferred edge direction.
        unsigned ex = 0, ey = 0;
        for (int v = 0; v < a.h; ++v)
            for (int u = 0; u < a.w; ++u) {
                auto t = a.at(u, v).a;
                ex += t != a.at((u + 1) % a.w, v).a;
                ey += t != a.at(u, (v + 1) % a.h).a;
            }
        U striped = max(ex, ey) * 100 >= 24 * w * y && max(ex, ey) > 2 * min(ex, ey);
        auto start = tail.size();
        float target = coverage(a, 1);
        bool leaves = false;
        switch (k) {
        case 4:
        case 32:
        case 34:
        case 35:
        case 37:
        case 51:
        case 52:
        case 63:
        case 65:
        case 66:
        case 104:
        case 144:
        case 145:
        case 215:
        case 228:
        case 243:
        case 283:
        case 284:
        case 298:
        case 367:
        case 376:
        case 392:
        case 548:
        case 560:
        case 625:
            leaves = true;
            break;
        }
        while (min(a.w, a.h) >= 16) {
            Image small = reduce(a);
            if (leaves) canopy(small);
            if ((k == 538 || k == 652) && a.w == 64) lattice(small);
            a = move(small);
            float gain = adjust(a, target);
            float normal = coverage(a, 1), fixed = coverage(a, gain);
            check(fabs(fixed - target) <= fabs(normal - target) + 1.e-6f);
            before += fabs(normal - target);
            after += fabs(fixed - target);
            ++levels;
            vector<H> level(a.p.size());
            for (int j = 0; j < a.h; ++j)
                for (int i = 0; i < a.w; ++i) {
                    auto c = a.at(i, j);
                    // Extend colors across the mask to prevent dark fringes.
                    if (!c.a) {
                        float sum = 0;
                        for (int yy = -1; yy <= 1; ++yy)
                            for (int xx = -1; xx <= 1; ++xx) {
                                auto p = a.at((i + xx + a.w) % a.w, (j + yy + a.h) % a.h);
                                sum += p.a;
                                c.r += p.r * p.a;
                                c.g += p.g * p.a;
                                c.b += p.b * p.a;
                            }
                        if (sum) {
                            c.r /= sum;
                            c.g /= sum;
                            c.b /= sum;
                        }
                    }
                    level[tile(i, j, a.w)] =
                        (nib(c.r) << 12) | (nib(c.g) << 8) | (nib(c.b) << 4) | nib(c.a * gain);
                }
            tail.insert(tail.end(), level.begin(), level.end());
        }
        headers.push_back({k, w, y, U((tail.size() - start) * 2), striped});
    }
    check(!headers.empty() && after < before);
    ofstream f("romfs/leaf.bin", ios::binary);
    U hdr[] = {0x3250494d, count, U(headers.size()), U(tail.size() * 2)};
    f.write((char *)hdr, sizeof hdr);
    f.write((char *)headers.data(), headers.size() * sizeof(headers.front()));
    f.write((char *)tail.data(), tail.size() * 2);
    f.close();
    check(bool(f));
    cout << "cutouts " << headers.size() << ", levels " << levels << ", bytes " << tail.size() * 2
         << ", mean absolute coverage error (pp) " << 100 * before / levels << " -> "
         << 100 * after / levels << endl;
} catch (const exception &e) {
    cerr << e.what() << endl;
    return 1;
}
