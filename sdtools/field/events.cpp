// Offline access to the same language and UI texture readers used by the port.
#include "frontend.cpp"
#include <iostream>
#include <set>
int main(int argc, char **argv) try {
    using namespace nfsu;
    if (argc != 2)
        return 2;
    std::filesystem::path root = argv[1];
    std::vector<unsigned char> lang, dynamic;
    std::vector<RaceTableIssue> problems;
    if (!load_race_image(root / "Languages/English.bin", lang, problems) ||
        !load_race_image(root / "Global/DYNTEX.BIN", dynamic, problems))
        return 3;
    CareerCatalog catalog;
    std::string error;
    if (!catalog.load(root, error))
        throw std::runtime_error(error);
    auto need = [&](bool good) {
        if (!good)
            throw std::runtime_error(error);
    };
    std::ofstream motion("motion.txt");
    std::set<unsigned> seen;
    // These are the playable career rounds in the handheld event map.
    for (unsigned event = 1; event <= 113; ++event) {
        if (event == 85)
            continue;
        const auto *row = find_race_event(catalog.events(), event);
        if (!row)
            return 4;
        for (unsigned round = 0; round < row->races.size(); ++round) {
            const auto &race = row->races[round];
            SupportedRaceSelection selection;
            if (!supported_race_selection(event, round, selection) ||
                selection.count != row->races.size() || selection.slot.track != race.track ||
                selection.slot.direction != race.direction)
                return 4;
            const unsigned track = race.track;
            const unsigned key = event >= 14                        ? track * 10 + race.direction
                                 : track == 1210 && !race.direction ? 12100
                                                                    : track;
            if (seen.insert(key).second)
                motion << key << " " << event << " " << round << "\n";
            const bool tournament = event == 6 || event == 9;
            const unsigned id = event >= 14  ? 200 + 4 * event + round
                                : tournament ? 10 * event + round
                                             : event;
            auto title = career_language(lang, bin_hash("EVENT_" + std::to_string(event) + "_TITLE"), "");
            auto summary =
                career_language(lang, bin_hash("EVENT_" + std::to_string(event) + "_DESCRIPTION"), "");
            auto route = career_language(lang, bin_hash("TRACK_NAME_" + std::to_string(track)), "");
            std::cout << event << " " << track << " " << route << " " << title << " " << summary << "\n";
            std::string bg = "TRACK_" + std::to_string(track), line = bg + "_SPLINE";
            if (track >= 1300)
                bg = track < 1305 ? "DRIFT_TRACKS_BACK" : "DRIFT_TRACKS_BACK2";
            else if (track >= 1100 && track < 1200)
                bg = track == 1101 || track == 1102 || track >= 1106 ? "SPRINT_TRACKS_BACK2"
                                                                     : "SPRINT_TRACKS_BACK";
            Image background, spline;
            need(texture(dynamic, bin_hash(bg), background, error));
            need(texture(dynamic, bin_hash(line), spline, error));
            // Console maps and splines may have different native resolutions.
            // Composite on the same 512-square grid as the PC export.
            auto plane = [](const Image& img) {
                if (!img.width || !img.height || 512 % img.width || 512 % img.height ||
                    img.rgba.size() != img.width * img.height * 4)
                    throw std::runtime_error("Invalid event texture " + std::to_string(img.width)
                                             + "x" + std::to_string(img.height));
                return [&img](unsigned x, unsigned y) {
                    return img.rgba.data() + 4 * ((y * img.height / 512) * img.width + x * img.width / 512);
                };
            };
            auto base = plane(background);
            auto overlay = plane(spline);
            std::vector<uint16_t> tile(256 * 256);
            for (unsigned y = 0; y < 256; ++y)
                for (unsigned x = 0; x < 256; ++x) {
                    unsigned rgb[3] = {};
                    for (int i = 0; i < 4; ++i) {
                        auto bg_pixel = base(x * 2 + i % 2, y * 2 + i / 2);
                        auto fg_pixel = overlay(x * 2 + i % 2, y * 2 + i / 2);
                        auto a = fg_pixel[3];
                        for (unsigned k = 0; k < 3; ++k)
                            rgb[k] += (bg_pixel[k] * (255 - a) + fg_pixel[k] * a + 127) / 255;
                    }
                    auto d = (y / 8 * 32 + x / 8) * 64;
                    for (unsigned b = 0; b < 3; ++b)
                        d += (((x >> b) & 1) + 2 * ((y >> b) & 1)) << (2 * b);
                    tile[d] = ((rgb[0] >> 5) << 11) | ((rgb[1] >> 4) << 5) | (rgb[2] >> 5);
                }
            auto save = [&](unsigned number, unsigned width) {
                std::ofstream output("romfs/event" + std::to_string(number) + ".dat", std::ios::binary);
                for (const auto &label : {title, route, summary}) {
                    if (label.empty() || label.size() >= width)
                        throw std::runtime_error("Invalid event label");
                    char text[240] = {};
                    std::memcpy(text, label.data(), label.size());
                    output.write(text, width);
                }
                output.write(reinterpret_cast<const char *>(tile.data()), tile.size() * 2);
                output.close();
                if (!output)
                    throw std::runtime_error("Writing event card");
            };
            save(id, 240);
            // The two original tournament cards used a shorter label stride.
            if (tournament && !round)
                save(event, 160);
        }
    }
    motion.close();
    if (!motion)
        return 8;
} catch (std::exception &e) {
    std::cerr << e.what() << "\n";
    return 5;
}
