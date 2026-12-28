// Export the initial placement and the local (untransformed) geometry of
// train, aircraft and other animated world objects. The handheld applies
// each track's motion at runtime.
#include "nfsu/posix_file_system.h"
#include "nfsu/race_gpu_scene.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <stdexcept>
#include <type_traits>

using namespace nfsu;
using U = std::uint32_t;

struct Vertex {
    float x, y, z, u, v;
    std::uint8_t r, g, b, a;
};
struct Batch {
    U start, count, texture, mesh;
};
static_assert(sizeof(Vertex) == 24 && sizeof(Batch) == 16 && sizeof(VehicleWorldTrigger) == 20);

template <class T> static void put(std::ostream &out, T item) {
    static_assert(std::is_trivially_copyable_v<T>);
    if constexpr (std::is_class_v<T>)
        __builtin_clear_padding(&item);
    out.write(reinterpret_cast<const char *>(&item), sizeof(item));
}

template <class T> static void array_data(std::ostream &out, const std::vector<T> &values) {
    put(out, U(values.size()));
    if (!values.empty())
        out.write(reinterpret_cast<const char *>(values.data()), sizeof(T) * values.size());
}

template <class T> static Vertex decode(const T &p) {
    auto color = [&](unsigned index) { return std::uint8_t(std::min(255, int(p.color[index]) * 2)); };
    return {p.px, p.pz, p.py, p.u, p.v, color(2), color(1), color(0), 255};
}

int main(int argc, char **argv) try {
    if (argc != 4)
        return 1;
    const std::filesystem::path root = argv[1];
    const unsigned event = std::stoul(argv[2]), round = std::stoul(argv[3]);
    SupportedRaceSelection pick;
    if (!supported_race_selection(event, round, pick))
        return 2;
    std::string error;
    auto need = [&](bool good) {
        if (!good)
            throw std::runtime_error(error);
    };
    auto gpu = std::make_unique<RaceGpuScene>();
    auto run = std::make_unique<RaceRun>();
    auto frame = std::make_unique<RaceGpuFrame>();
    gpu->set_sky(false);
    need(gpu->set_original_draw_distance(true));
    need(gpu->load(posix_file_system(), root, error, nullptr, nullptr, false, false, true, nullptr,
                   nullptr, event, false, round));
    need(run->set_event(event, error, round));
    if (pick.slot.track < 1300)
        need(run->set_free_drive(true, error));
    need(run->prepare_metadata(root, error));
    need(run->start(root, gpu->track(), error));
    auto &session = run->session();
    need(gpu->frame(session, *frame, error));

    std::set<std::array<size_t, 6>> slices;
    std::map<size_t, U> texture_ids;
    std::vector<std::vector<std::uint8_t>> textures;
    std::vector<Vertex> vertices;
    std::vector<Batch> batches;
    std::ofstream materials("materials.txt");
    auto &commands = frame->commands;
    auto &resources = commands.resource_table().resources;
    for (size_t i = 0; i < commands.draw_count(); ++i) {
        auto view = commands.draw_view(i);
        const auto &draw = view.definition;
        if (draw.name.find("world model group ") != 0)
            continue;
        if (!slices
                 .insert({draw.vertex_resource, draw.index_resource, draw.first_vertex, draw.first_index,
                          draw.index_count, draw.texture_resource})
                 .second)
            continue;
        const auto &vb = resources.at(draw.vertex_resource);
        const auto &ib = resources.at(draw.index_resource);
        if (!vb.data || !ib.data || !draw.index_count || draw.index_count % 3 ||
            draw.first_index > ib.elements || draw.index_count > ib.elements - draw.first_index)
            throw std::runtime_error("Invalid motion index buffer");
        const auto *indices = reinterpret_cast<const std::uint16_t *>(ib.data) + draw.first_index;
        auto [it, first] = texture_ids.emplace(draw.texture_resource, U(textures.size()));
        if (first) {
            std::vector<std::uint8_t> texture(8 * 8 * 4, 255);
            U w = 8, h = 8, format = 0;
            if (draw.texture_resource != kNoHandle) {
                const auto &source = resources.at(draw.texture_resource);
                w = source.texture.width;
                h = source.texture.height;
                format = U(source.texture.format);
                if (!w || !h || !source.data)
                    throw std::runtime_error("Invalid motion texture");
                texture.assign(source.data, source.data + source.bytes);
            }
            const U header[] = {w, h, format};
            const auto *bytes = reinterpret_cast<const std::uint8_t *>(header);
            texture.insert(texture.begin(), bytes, bytes + sizeof(header));
            textures.push_back(std::move(texture));
        }
        auto hash = gpu->track().scene.region.meshes.at(draw.mesh).mesh_hash;
        materials << draw.pipeline.name << '\n';
        batches.push_back({U(vertices.size()), U(draw.index_count), it->second, U(hash)});
        for (size_t j = 0; j < draw.index_count; ++j) {
            size_t k = draw.first_vertex + indices[j];
            if (k >= vb.elements)
                throw std::runtime_error("Invalid motion vertex");
            if (vb.element_bytes == sizeof(MeshVertex))
                vertices.push_back(decode(reinterpret_cast<const MeshVertex *>(vb.data)[k]));
            else if (vb.element_bytes == sizeof(TrackVertex))
                vertices.push_back(decode(reinterpret_cast<const TrackVertex *>(vb.data)[k]));
            else
                throw std::runtime_error("Invalid motion vertex stride");
        }
    }
    materials.close();
    if (!materials)
        throw std::runtime_error("Writing motion materials");

    const auto &course = session.course();
    const U count = course.world_objects.size();
    if (count > 32 || (count == 0) != batches.empty())
        return 3;
    std::ofstream motion("motion.bin", std::ios::binary);
    put(motion, count);
    array_data(motion, course.train_triggers);
    array_data(motion, course.plane_triggers);
    for (const auto &object : course.world_objects) {
        put(motion, object.type);
        put(motion, object.model);
        put(motion, object.motion_collision);
        put(motion, object.path_cache);
        put(motion, object.visual_motion);
        put(motion, object.animation);
        put(motion, object.animation_flags);
        put(motion, object.animation_rate);
        put(motion, object.animation_hold);
    }
    motion.close();
    std::ofstream out("motion.raw", std::ios::binary);
    array_data(out, batches);
    array_data(out, vertices);
    put(out, U(textures.size()));
    for (const auto &texture : textures)
        array_data(out, texture);
    out.close();
    if (!out || !motion)
        throw std::runtime_error("Writing motion data");
    std::printf("Track %d, %u objects, %zu batches, %zu vertices\n", run->track_number(), count,
                batches.size(), vertices.size());
} catch (const std::exception &e) {
    std::fprintf(stderr, "Motion converter: %s\n", e.what());
    return 1;
}
