#include <cstdint>
#ifdef _WIN32
#define EXPORT __declspec(dllexport)
#else
#define EXPORT
#endif
extern "C" EXPORT int split(const uint8_t *p, int n, int *out) {
    static uint32_t map[256] = {};
    if (!map[0]) {
        uint32_t r = 23475623;
        for (auto &x : map) {
            r ^= r << 13;
            r ^= r >> 17;
            r ^= r << 5;
            x = r;
        }
    }
    int count = 0;
    for (int i = 0; i < n;) {
        int end = i + 4096 < n ? i + 4096 : n;
        i = i + 240 < end ? i + 240 : end;
        uint32_t h = 0;
        while (i < end) {
            h = (h << 1) + map[p[i++]];
            if (!(h & 1023))
                break;
        }
        out[count++] = i;
    }
    return count;
}
