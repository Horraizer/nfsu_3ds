// Non-drift road grids use setup PC EVENT CAR DIFFICULTY ROUND0.
// --physics skips textures, engines and scenery for alternate difficulties.
// Events through 6 retain the old three-rival DED1 header and start timing.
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

struct V {
    float x, y, z, u, v, nx, ny, nz;
};
void visual(const IntroGridActor &a, unsigned id) {
    auto anchors = collect_car_glow_anchors(*a.frame);
    ofstream lights("markers" + to_string(id) + ".txt");
    if (a.neon && a.neon->enabled) {
        lights << "neon";
        for (auto k : a.neon->color.base)
            lights << " " << k;
        lights << endl;
    }
    for (unsigned n = 0; n < anchors.size(); n++)
        for (auto &b : anchors[n])
            if (b.present)
                lights << "lamp " << n << " " << b.slot.x << " " << b.slot.y << " " << b.slot.z << " "
                       << b.normal.x << " " << b.normal.y << " " << b.normal.z << endl;
    auto &scene = a.frame->scene;
    printf("vehicle %u %s %s %s instances %zu %zu draws %zu paint %zu\n", id,
           a.assets.car_type_name.c_str(), a.config.visual.name.c_str(), a.config.event_label.c_str(),
           a.base_instances.size(), scene.instances.size(), scene.draws.size(),
           a.frame->skin_binding.source);
    ofstream out("model" + to_string(id) + ".raw", ios::binary);
    auto val = [&](U u) { out.write((char *)&u, 4); };
    val(scene.textures.size());
    for (auto &t : scene.textures) {
        val(t.width);
        val(t.height);
        val(U(t.storage));
        val(t.alpha_test_mode);
        val(t.alpha_blend_mode);
        val(t.payload().size());
        out.write((char *)t.payload().data(), t.payload().size());
    }
    for (auto &inst : a.base_instances) {
        auto &mesh = scene.meshes.at(inst.mesh);
        auto m = inst.transform;
        for (auto &d : scene.draws)
            if (d.mesh == inst.mesh && d.index_count) {
                auto tex = d.texture;
                if (inst.brake_left_texture != kNoHandle && d.texture_hash == kBrakeGlobalHash)
                    tex = inst.brake_left_texture;
                val(inst.part_slot);
                val(inst.copy);
                val(tex);
                val(d.index_count);
                val(inst.lamp_mode);
                val(d.material_key_hash);
                out.write((char *)&inst.animation_pivot, 12);
                for (unsigned i = d.first_index; i < d.first_index + d.index_count; i++) {
                    auto t = mesh.triangles.at(i / 3);
                    const auto &p = mesh.vertices.at(i % 3 == 0 ? t.a : i % 3 == 1 ? t.b : t.c);
                    auto x = [&](int j) {
                        return p.px * m[j] + p.pz * m[4 + j] + p.py * m[8 + j] + m[12 + j];
                    };
                    auto n = [&](int j) { return p.nx * m[j] + p.nz * m[4 + j] + p.ny * m[8 + j]; };
                    V v{-x(1), x(0), x(2), p.u, p.v, -n(1), n(0), n(2)};
                    out.write((char *)&v, sizeof v);
                }
            }
    }
    lights.close();
    out.close();
    if (!out || !lights)
        throw runtime_error("model");
}
int main(int argc, char **argv) try {
    if (argc != 6 && argc != 7)
        return 2;
    const bool physicsOnly = argc == 7 && string(argv[6]) == "--physics";
    if (argc == 7 && !physicsOnly)
        return 2;
    const unsigned diff = stoul(argv[4]);
    if (diff > 2)
        return 2;
    filesystem::path root = argv[1];
    string err;
    auto need = [&](bool ok) {
        if (!ok)
            throw runtime_error(err);
    };
    const unsigned event = std::stoul(argv[2]);
    const string car = argv[3];
    unsigned rnd = stoul(argv[5]);
    SupportedRaceSelection selection;
    if (!supported_race_selection(event, rnd, selection) || selection.type == RaceType::drift)
        return 4;
    VehicleUpgradeLevels levels{};
    IntroGrid g;
    TournamentTrafficRoster roster;
    if (!event)
        need(load_intro_grid(root, g, err));
    else
        for (unsigned index = 0; index <= rnd; ++index) {
            g = IntroGrid{};
            need(load_race_grid(root, event, car, diff, g, err, &levels, nullptr, index,
                                GridPlayerVisuals::prepare, nullptr, nullopt, nullopt, &roster));
        }
    filesystem::create_directories("romfs");
    auto &desc = *g.setup;
    printf("track %s laps %d direction %d traffic %d\n", g.course.name.c_str(), desc.race.laps,
           desc.race.direction, desc.traffic.selector);
    auto who = find_if(g.actors.begin(), g.actors.end(),
                       [](auto &a) { return a.config.role == Event0Role::human; });
    if (who == g.actors.end() ||
        g.actors.size() > 4 ||
        g.traffic.size() > kRaceTrafficCapacity)
        throw runtime_error("no human");
    auto &p = *who;
    if (p.assets.car_type_name != car)
        throw runtime_error("wrong player");
    if (!event) {
        if (!p.config.performance)
            throw runtime_error("Missing intro vehicle setup");
        levels = *p.config.performance;
    }
    if (!physicsOnly)
        visual(p, 0);
    unsigned j = 1;
    vector<RaceRivalSetup> rivals;
    array<int, 3> contexts{};
    for (auto &a : g.actors)
        if (a.config.role == Event0Role::opponent) {
            contexts.at(rivals.size()) = a.config.selected_context;
            rivals.push_back({a.placement_spec, a.pose, a.hull, a.config.event_label, a.config.visual.car,
                              a.config.ai_mode, a.config.config_id});
            if (!physicsOnly)
                visual(a, j++);
        }
    vector<RaceTrafficSetup> traffic;
    for (auto &a : g.traffic) {
        traffic.push_back(
            {a.placement_spec, a.hull, a.assets.car_type_name, unsigned(a.assets.car_type)});
        if (!physicsOnly)
            visual(a, j++);
    }
    TrackSlice track;
    need(load_track_slice(posix_file_system(), root, track, err, nullptr, nullptr, event, false, rnd));
    RaceRun run;
    need(run.set_event(event, err, rnd));
    need(run.set_difficulty(diff, err));
    need(run.set_car(p.assets.car_type_name, err));
    need(run.set_steering(live_race_steering(false), err));
    need(run.set_performance_levels(levels, err));
    need(run.set_intro_grid(p.pose, p.hull, rivals, contexts, err, p.config.final_grid));
    need(run.set_intro_traffic(traffic, err,
                               g.startup_random ? optional{g.startup_random->before_world} : nullopt));
    need(run.prepare_metadata(root, err));
    need(run.start(root, track, err));
    auto &s = run.session();
    auto &course = s.course();
    printf("pose %.4f %.4f %.4f heading %.4f spec %zu racer %zu course %.2f\n", course.start.ground.x,
           course.start.ground.y, course.start.ground.z, course.start.heading, sizeof(VehicleSpec),
           s.rival_count(), course.route.spline.path_length);
    square::Field field;
    field.position = p.config.final_grid;
    field.racers = rivals;
    field.context = contexts;
    field.traffic = traffic;
    field.body = p.hull;
    field.selector = desc.traffic.selector;
    field.decision = desc.track.ai_decision_start;
    field.spacing = desc.track.traffic_start_spacing[desc.race.direction];
    field.clearance = desc.track.traffic_start_clearance[desc.race.direction];
    memcpy(&field.weight, &desc.raw_event_words.at(0x12c / 4), 4);
    need(race_rival_throttle_cap(desc.raw_event_words.at(0x148 / 4), field.cap));
    if (g.startup_random)
        field.seed =
            event ? g.startup_random->before_world % 0x7fffffffU : g.startup_random->before_world;
    need(load_race_start_timing(root, event, field.countdown, field.cinematic, err, rnd));
    field.end = RaceWorldContactProbe::end(s);
    need(load_race_camera_table(root / "Global/GLOBALB.BUN", p.assets, field.camera, err));
    field.timed = event > 6;
    if (field.timed) {
        field.deadline = s.time_limit_ticks();
        field.tail = RaceWorldContactProbe::tail(s);
        field.clockSeed = run.session().world_random_state();
        field.countdown = s.timing_config().countdown_step_seconds;
        field.cinematic = 0;
    }
    printf("runtime grid=%zu traffic=%zu deadline=%d countdown=%f tail=%u seed=%u\n", g.actors.size(),
           g.traffic.size(), field.deadline, field.countdown, field.tail, field.clockSeed);
    for (unsigned i = 0; i < rivals.size(); i++) {
        constexpr unsigned ix[] = {1, 2, 0, 3};
        const unsigned grid = i + 1 + (i + 1 >= field.position);
        field.racers[i].start_road = desc.track.rival_start_roads[4 * desc.race.direction + ix[grid - 1]];
    }
    printf("cap %.3f catchup %.3f clock %.3f %.3f %.3f seed %08x spacing %.2f air %.2f\n", field.cap,
           field.weight, field.countdown, field.cinematic, field.end, field.seed, field.spacing,
           field.clearance);
    auto spec = s.spec();
    auto copy = course;
    if (!physicsOnly && event >= 2) {
        RaceProps props;
        need(props.load(root, err, copy.name, desc.race.track, desc.race.direction));
        auto wf = fopen("romfs/world.bin", "wb");
        need(wf && RaceWorldContactProbe::scenery<true>(wf, copy) &&
             RaceWorldContactProbe::props<true>(wf, props));
        need(fclose(wf) == 0);
    }
    auto f = fopen("romfs/contact.bin", "wb");
    need(f && square::transfer<true>(f, copy, spec));
    need(fclose(f) == 0);
    f = fopen("romfs/field.bin", "wb");
    need(f && field.io<true>(f));
    need(fclose(f) == 0);
    printf("vehicle z %.3f ground %.3f com %.3f %.3f %.3f hub %.3f level %u\n", s.car().position.z,
           course.start.ground.z, spec.handling.centre_of_mass[0], spec.handling.centre_of_mass[1],
           spec.handling.centre_of_mass[2], spec.handling.wheels[0].vertical, levels.engine_a);
    if (physicsOnly && event == 2) {
        f = fopen("romfs/player.bin", "wb");
        need(f && RaceWorldContactProbe::hull<true>(f, field.body) &&
             square::block<true>(f, &field.camera));
        need(fclose(f) == 0);
    }
    if (physicsOnly || event < 2)
        return 0;
    auto ok = need;
    auto select = audio::engine_audio_selection(p.assets.car_type_name, levels.engine_a);
    f = fopen("romfs/engine.dat", "wb");
    if (!f)
        return 3;
    put(f, unsigned(select.group));
    put(f, unsigned(select.upgrade));
    CarAssets assets;
    ok(load_car_assets(root / "Global/GLOBALB.BUN", p.assets.car_type_name, assets, err));
    std::ifstream params(root / "Global/GLOBALB.BUN", std::ios::binary);
    params.seekg(assets.record_offset + 0x9c0 + select.upgrade * 0x64);
    std::array<unsigned char, 100> tuning{};
    if (!params.read((char *)tuning.data(), 100))
        return 11;
    put(f, tuning);
    for (auto path : {select.engine, select.exhaust}) {
        std::ifstream stream(root / path, std::ios::binary);
        std::vector<std::uint8_t> b((std::istreambuf_iterator<char>(stream)), {});
        auto bank = audio::parse_abk(b);
        printf("%s %zu count %zu", path.c_str(), b.size(), bank.samples.size());
        for (int i = 0; i < 4; i++)
            printf(" %d/%u/%u", i, bank.samples.at(i).frames, bank.samples.at(i).rate);
        puts("");
        put(f, unsigned(b.size()));
        need(fwrite(b.data(), 1, b.size(), f) == b.size());
    }
    need(fclose(f) == 0);
} catch (exception &e) {
    cerr << "ERROR " << e.what() << endl;
    return 1;
}
