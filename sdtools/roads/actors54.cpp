// Decode each finished grid with the same scenery and prop reader as the game.
// One line per world keeps the actor list associated with its grid and car.
#include "nfsu/audio.h"
#include "../../port/world_pack.h"

#include <cstdio>
#include <iostream>
#include <memory>
#include <string>

int main() {
    std::string name;
    while (std::getline(std::cin, name)) {
        std::unique_ptr<FILE, decltype(&std::fclose)> f(std::fopen(name.c_str(), "rb"), std::fclose);
        nfsu::VehicleTrackCourse course;
        nfsu::RaceProps props;
        if (!f || !nfsu::RaceWorldContactProbe::scenery<false>(f.get(), course) ||
            !nfsu::RaceWorldContactProbe::props<false>(f.get(), props) ||
            std::fgetc(f.get()) != EOF || std::ferror(f.get())) {
            std::cerr << "Invalid 3DS world actor data in " << name << '\n';
            return 1;
        }
        std::cout << props.objects().size();
        for (const auto& actor : props.objects())
            std::cout << ' ' << actor.section << ' ' << actor.instance << ' ' << actor.model;
        std::cout << '\n';
    }
    return std::cin.eof() && std::cout.flush() ? 0 : 1;
}
