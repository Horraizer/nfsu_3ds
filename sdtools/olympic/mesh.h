#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace olympic {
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
struct Snap {
    float s;
    U first, n;
};
struct Aim {
    float x, y, z, dx, dy;
};
static_assert(sizeof(Batch) == 32 && sizeof(Vertex) == 16 && sizeof(Snap) == 12 && sizeof(Aim) == 20);
template <class T> vector<T> read(ifstream &f, size_t n) {
    vector<T> a(n);
    if (n && !f.read(reinterpret_cast<char *>(a.data()), sizeof(T) * n))
        throw runtime_error("truncated mesh or visibility table");
    return a;
}
template <class T> void dump(ofstream &f, const vector<T> &v) {
    if (!v.empty()) f.write(reinterpret_cast<const char *>(v.data()), v.size() * sizeof(T));
}
} // namespace olympic
