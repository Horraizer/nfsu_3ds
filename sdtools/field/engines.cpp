// Build the player banks, upgrade pairs and the shared rival engine archive.
// Its offsets must agree with the table used at runtime by rivals33.h.
#include "nfsu/audio.h"
#include "nfsu/car_assets.h"
#include "nfsu/engine_audio.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace nfsu;

struct Info {
    const char *car;
    unsigned tier, group, params, bank[3][2];
};
constexpr Info cars[] = {
#ifdef UG_EDITION_ACTORS
#include "edition_actors.inc"
#else
#include "../../actors33.inc"
#endif
};

static void write_file(const fs::path &path, const std::string &bytes) {
    std::ofstream file(path, std::ios::binary);
    file.write(bytes.data(), bytes.size());
    file.close();
    if (!file)
        throw std::runtime_error("Cannot write " + path.string());
}

static std::string u32(std::uint32_t value) {
    return std::string(reinterpret_cast<const char *>(&value), sizeof(value));
}

static std::string read_bank(const fs::path &path, const Info &info) {
    std::ifstream input(path, std::ios::binary);
    auto size = fs::file_size(path);
    if (!size || size > 1048576)
        throw std::runtime_error("Invalid bank " + path.string());
    std::vector<std::uint8_t> data(size);
    if (!input.read(reinterpret_cast<char *>(data.data()), size))
        throw std::runtime_error("Cannot read " + path.string());
    audio::EngineAudioGraph graph;
    graph.load(data, info.group, info.tier);
    auto bank = audio::parse_abk(data);
    // Normalized PS2 and Xbox engine loops retain their authored clock rates.
#ifdef UG_EDITION_ACTORS
    constexpr unsigned max_rate = 48155;
#else
    constexpr unsigned max_rate = 48000;
#endif
    unsigned mask = 0;
    for (const auto &sample : bank.samples) {
        if (!sample.rate || sample.rate > max_rate || sample.channels != 1 || sample.index < 1 ||
            sample.index > 4 || !sample.frames || sample.frames > 250000)
            throw std::runtime_error("Invalid sample in " + path.string());
        mask |= 1u << (sample.index - 1);
    }
    if (bank.samples.size() != 4 || mask != 15)
        throw std::runtime_error("Missing engine samples in " + path.string());
    return std::string(reinterpret_cast<const char *>(data.data()), data.size());
}

int main(int argc, char **argv) try {
    if (argc != 2)
        return 2;
    const fs::path root = argv[1];
    const auto global = root / "Global/GLOBALB.BUN";
    const fs::path output = "romfs";
    std::ifstream input(global, std::ios::binary);
    std::string archive, error;
    std::map<std::string, std::pair<unsigned, unsigned>> offsets;
    std::map<std::string, std::string> pairs;
    for (const auto &info : cars) {
        const auto base = output / "grids/1" / info.car;
        fs::create_directories(base);
        CarAssets assets;
        if (!load_car_assets(global, info.car, assets, error))
            throw std::runtime_error(error);
        auto selection = audio::engine_audio_selection(info.car, info.tier);
        if (info.group != selection.group || info.tier != selection.upgrade ||
            archive.size() != info.params)
            throw std::runtime_error("Unexpected engine layout");
        std::string params(100, 0);
        input.seekg(assets.record_offset + 0x9c0 + info.tier * params.size());
        if (!input.read(params.data(), params.size()))
            throw std::runtime_error("Engine parameters");
        archive += params;
        std::string pair;
        unsigned index = 0;
        for (const auto &name : {selection.engine, selection.exhaust}) {
            auto [it, first] = offsets.try_emplace(name, archive.size(), 0u);
            if (first) {
                auto bank = read_bank(root / name, info);
                it->second.second = static_cast<unsigned>(bank.size());
                archive += bank;
            }
            const auto [offset, length] = info.bank[index++];
            if (offset != it->second.first || length != it->second.second)
                throw std::runtime_error("Unexpected engine bank offset for " + name);
            pair += u32(length);
            pair.append(archive, offset, length);
        }
        if (!info.tier) {
            write_file(base / "engine.dat", u32(info.group) + u32(info.tier) + params + pair);
            std::cout << info.car << '\n';
        } else {
            auto tier = std::to_string(info.tier);
            write_file(base / ("tune" + tier + ".dat"), params);
            std::string name = "pair" + std::to_string(info.group) + "u" + tier + ".dat";
            auto [it, first] = pairs.emplace(name, pair);
            if (!first && it->second != pair)
                throw std::runtime_error("Mismatched banks " + name);
        }
    }
    for (const auto &[name, bytes] : pairs)
        write_file(output / name, bytes);
    write_file(output / "actors33.bin", archive);
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
