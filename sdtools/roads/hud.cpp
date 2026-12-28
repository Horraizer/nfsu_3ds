#include "nfsu/turbo_audio.h"
#include "nfsu/collision_audio.h"
#include "nfsu/intro_grid.h"
#include <iostream>
#include "nfsu/race_hud.h"
#include "nfsu/frontend.h"
#include "nfsu/frontend_scene.h"
#include "nfsu/audio.h"
#include "nfsu/engine_audio.h"
#include "nfsu/race_gpu_scene.h"
#include <fstream>
#include "nfsu/car_assets.h"
#include <cstdio>
#include <stdexcept>
using namespace nfsu;
namespace fs = std::filesystem;
template <class T> void put(FILE *f, const T &item) {
    if (fwrite(&item, sizeof item, 1, f) != 1)
        throw std::runtime_error("file");
}
void texture(FILE *f, const unsigned char *rgba, unsigned w, unsigned h, unsigned stride) {
    auto mort = [](unsigned v) { return (v & 1) | ((v & 2) << 1) | ((v & 4) << 2); };
    std::vector<unsigned short> bits(w * h);
    for (unsigned y = 0; y < h; y++)
        for (unsigned x = 0; x < w; x++) {
            auto p = rgba + 4 * (y * stride + x);
            unsigned j = ((y / 8) * (w / 8) + x / 8) * 64 + 2 * mort(y) + mort(x);
            bits[j] = (p[0] >> 4) * 4096 + (p[1] >> 4) * 256 + (p[2] >> 4) * 16 + (p[3] >> 4);
        }
    if (fwrite(bits.data(), 2, w * h, f) != w * h)
        throw std::runtime_error("tex");
}
int main(int argc, char **argv) try {
    fs::path root = argv[1];
    std::string err;
    auto ok = [&](bool v) {
        if (!v)
            throw std::runtime_error(err);
    };
    RaceHudAtlas a;
    ok(load_race_hud_atlas(root, a, err, true, true, false, std::stoul(argv[2])));
    printf("atlas %d map %d lap %d countdown %d %d\n", a.height, a.map.valid, a.lap_ready,
           a.countdown_ready, int(sizeof a.map));
    if (!a.boost_ready)
        return 5;
    FILE *f = fopen("romfs/hud.dat", "wb");
    if (!f)
        return 2;
    put(f, a.map);
    put(f, a.lap_fonts);
    put(f, a.lap_font_heights);
    put(f, a.finish_kerning);
    put(f, a.countdown.position);
    put(f, a.countdown.color);
    texture(f, a.rgba.data(), 1024, 512, 1024);
    texture(f, a.rgba.data() + 4 * 1537, 256, 256, 1024);
    put(f, 0x424f4f53u);
    fclose(f);
    return 0;
} catch (std::exception &e) {
    std::cerr << e.what() << std::endl;
    return 1;
}
