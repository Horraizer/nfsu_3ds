#include "nfsu/audio.h"
#include <bits/stdc++.h>
#include "nfsu/intro_grid.h"
#include "nfsu/race_gpu_scene.h"
#include "nfsu/posix_file_system.h"
#include "grid.h"
#include "nfsu/race_setup.h"
using namespace nfsu;
using namespace std;
using U = unsigned;
#include "nfsu/engine_audio.h"
template <class T> void put(FILE *f, const T &item) {
    if (fwrite(&item, sizeof item, 1, f) != 1)
        throw std::runtime_error("file");
}

#include "nfsu/start_crowd.h"
int main(int argc, char **argv) try {
    if (argc != 5)
        return 2;
    filesystem::path root = argv[1];
    string err;
    auto need = [&](bool ok) {
        if (!ok)
            throw runtime_error(err);
    };
    unsigned ev = stoul(argv[2]), rnd = stoul(argv[3]);
    TrackSlice track;
    need(load_track_slice(posix_file_system(), root, track, err, nullptr, nullptr, ev, false, rnd));
    for (auto car : {"MIATA", "GOLF", "CIVIC", "PEUGOT", "NEON"}) {
        RaceRun run;
        VehicleUpgradeLevels levels{};
        need(run.set_event(ev, err, rnd));
        need(run.set_car(car, err));
        need(run.set_difficulty(1, err));
        need(run.set_performance_levels(levels, err));
        need(run.prepare_metadata(root, err));
        need(run.start(root, track, err));
        auto &s = run.session();
        auto copy = s.course();
        auto spec = s.spec();
        SupportedRaceSelection pick;
        need(supported_race_selection(ev, rnd, pick));
        VehiclePose pose;
        need(load_drift_start_pose(root, copy, pose, err, pick.region));
        const string dst = string("worlds/") + to_string(stoul(argv[4])) + "/" + car + "/";
        filesystem::create_directories(dst);
        auto open = [&](string name) {
            auto f = fopen((dst + name).c_str(), "wb");
            need(f);
            return f;
        };
        auto f = open("contact.bin");
        need(square::transfer<true>(f, copy, spec));
        need(fclose(f) == 0);
        f = open("pose.bin");
        put(f, pose.ground);
        put(f, pose.heading);
        put(f, pose.speed);
        need(fclose(f) == 0);
        RaceProps props;
        need(props.load(root, err, copy.name, pick.slot.track, 0));
        f = open("world.bin");
        need(RaceWorldContactProbe::scenery<true>(f, copy) &&
             RaceWorldContactProbe::props<true>(f, props));
        need(fclose(f) == 0);
        square::Field field;
        f = fopen((string("romfs/grids/1/") + car + "/field.bin").c_str(), "rb");
        need(f && field.io<false>(f) && fgetc(f) == EOF && !ferror(f));
        need(fclose(f) == 0);
        need(load_race_start_timing(root, ev, field.countdown, field.cinematic, err, rnd));
        field.end = RaceWorldContactProbe::end(s);
        field.timed = ev > 6;
        f = open("field.bin");
        need(field.io<true>(f));
        need(fclose(f) == 0);
        cout << car << " start " << pose.ground.x << " " << pose.ground.y << " time " << field.countdown
             << " camera " << field.cinematic << endl;
    }
} catch (exception &e) {
    cerr << "ERROR " << e.what() << endl;
    return 1;
}
