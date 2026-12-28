// Export only the part variants referenced by the 3DS runtime. The temporary
// meshes store positions, UVs and normals in the renderer's coordinate system.
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>
#include "nfsu/career_garage.h"
#include "nfsu/career_ride.h"
#include "nfsu/frontend_scene.h"
#include "nfsu/race_gpu_scene.h"
#include "nfsu/race_setup.h"
using namespace nfsu;
using namespace std;
using U = uint32_t;

constexpr struct {
  const char* car;
  U slot, key;
} body[] = {
#include "../../body33.inc"
};
constexpr U rims[] = {
#include "../../hubs33.inc"
};
struct V {
  float x, y, z, u, v, nx, ny, nz;
};
void visual(const StockFrame& frame,
            const filesystem::path& file,
            unsigned slot,
            bool export_markers) {
  if (export_markers) {
    auto anchors = collect_car_glow_anchors(frame);
    ofstream lights("markers.txt");
    for (unsigned n = 0; n < anchors.size(); n++)
      for (auto& b : anchors[n])
        if (b.present)
          lights << "lamp " << n << " " << b.slot.x << " " << b.slot.y << " "
                 << b.slot.z << "\n";
    lights.close();
    if (!lights)
      throw runtime_error("writing markers");
  }
  const auto& scene = frame.scene;
  ofstream out(file, ios::binary);
  auto val = [&](U u) { out.write((char*)&u, 4); };
  auto keep = [&](unsigned j) {
    return !slot || slot == 30 || slot == j ||
           ((slot == 2 || slot == 6) && (j == 15 || j == 18));
  };
  set<unsigned> used;
  for (auto& inst : scene.instances)
    if (keep(inst.part_slot))
      for (auto& d : scene.draws)
        if (d.mesh == inst.mesh && d.index_count)
          used.insert(d.texture);
  val(scene.textures.size());
  unsigned ti = 0;
  for (auto& t : scene.textures) {
    if (slot && slot != 30 &&
        (!used.count(ti) ||
         (slot != 12 && t.width == 512 && t.height == 512))) {
      ti++;
      for (int k = 0; k < 6; k++)
        val(0);
      continue;
    }
    ti++;
    val(t.width);
    val(t.height);
    val(U(t.storage));
    val(t.alpha_test_mode);
    val(t.alpha_blend_mode);
    val(t.payload().size());
    out.write((char*)t.payload().data(), t.payload().size());
  }
  for (auto& inst : scene.instances)
    if (keep(inst.part_slot)) {
      auto& mesh = scene.meshes.at(inst.mesh);
      auto m = inst.transform;
      for (auto& d : scene.draws)
        if (d.mesh == inst.mesh && d.index_count) {
          auto tex = d.texture;
          if (inst.brake_left_texture != kNoHandle &&
              d.texture_hash == kBrakeGlobalHash)
            tex = inst.brake_left_texture;
          val(inst.part_slot);
          val(inst.copy);
          val(tex);
          val(d.index_count);
          val(inst.lamp_mode);
          val(d.material_key_hash);
          out.write((char*)&inst.animation_pivot, 12);
          for (unsigned i = d.first_index; i < d.first_index + d.index_count;
               i++) {
            auto t = mesh.triangles.at(i / 3);
            const auto& p = mesh.vertices.at(i % 3 == 0   ? t.a
                                             : i % 3 == 1 ? t.b
                                                          : t.c);
            auto x = [&](int j) {
              return p.px * m[j] + p.pz * m[4 + j] + p.py * m[8 + j] +
                     m[12 + j];
            };
            auto n = [&](int j) {
              return p.nx * m[j] + p.nz * m[4 + j] + p.ny * m[8 + j];
            };
            V v{-x(1), x(0), x(2), p.u, p.v, -n(1), n(0), n(2)};
            out.write((char*)&v, sizeof v);
          }
        }
    }
  out.close();
  if (!out)
    throw runtime_error("writing " + file.string());
}

int main(int argc, char** argv) try {
  if (argc < 4)
    return 2;
  const filesystem::path root = argv[1];
  const string car = argv[2], mode = argv[3];
  string error;
  auto need = [&](bool ok) {
    if (!ok)
      throw runtime_error(error);
  };
  CareerCatalog c;
  need(c.load(root, error));
  ifstream file(root / "Global/GLOBALB.BUN", ios::binary);
  vector<unsigned char> bytes(istreambuf_iterator<char>(file), {});
  CareerProfile p;
  p.car = car;
  StockFrameInputs inputs;
  CarAssets assets;
  need(load_car_assets(root / "Global/GLOBALB.BUN", car, assets, error));
  need(read_car_frame_inputs(root, assets, inputs, true, error));
  need(read_exhaust_family_inputs(root, inputs));
  StockFrameGeometryCache cache;
  need(build_stock_frame_geometry_cache(inputs, cache, error));
  auto emit = [&](unsigned slot, unsigned key) {
    auto q = p;
    if (key && slot != 12)
      q.ride.installed.at(slot) = key;
    CareerRideSetup ride;
    need(resolve_career_ride(bytes, c, q, ride, error));
    if (slot == 12) {
      auto model = find_car_part(c.tuning().parts(), bin_hash(car), 12,
                                 kAnyPartName, kNoCarPart, int(key));
      if (model == kNoCarPart)
        throw runtime_error("missing engine");
      ride.request.installed_parts.records[12] = model;
      for (const auto& part : c.tuning().parts().records)
        if (part.slot == 30 && part.hash_0c == bin_hash("HOSE")) {
          ride.request.installed_parts.preview = part.index;
          break;
        }
    }
    // The Civic STRIKE bumper is absent at LOD 0.
    if (car == "CIVIC" && slot == 2 && key == 89625291u)
      ride.request.lod = 1;
    StockFrame frame;
    need(prepare_stock_frame(inputs, ride.request, ride.skin, frame, error,
                             true, &cache));
    const auto id = to_string(slot) + "_" + to_string(key);
    if (slot == 31 || slot == 30) {
      for (auto& t : frame.scene.textures)
        if (t.width == 512 && t.height == 512) {
          if (t.payload().size() != 512 * 512 * 4 ||
              !ofstream(id + ".rgba", ios::binary)
                   .write((const char*)t.payload().data(), t.payload().size()))
            throw runtime_error("writing skin " + id);
          return;
        }
      throw runtime_error("missing skin " + id);
    }
    if (slot &&
        none_of(frame.scene.instances.begin(), frame.scene.instances.end(),
                [&](auto& inst) { return inst.part_slot == slot; }))
      throw runtime_error("missing part " + id);
    // The shipped shop meshes for these three cars use the STYLE04
    // brake-light anchors for their flare, even on the stock body.
    const bool style = car == "IMPREZA" || car == "INTEGRA" || car == "SKYLINE";
    const bool anchors =
        style ? slot == 14 && key == bin_hash(car + "_STYLE04_BRAKELIGHT")
              : !slot;
    visual(frame, id + ".raw", slot, anchors);
  };
  if (mode == "wheels") {
    for (auto key : rims)
      emit(17, key);
  } else if (mode == "body") {
    emit(0, 0);
    for (unsigned tier = 1; tier <= 3; tier++)
      emit(12, tier);
    for (auto key : {3099377122u, 3099377123u})
      emit(30, key);
    for (int i = 4; i < argc; ++i)
      emit(31, stoul(argv[i]));
    ofstream table("parts.txt");
    set<pair<U, U>> wanted;
    for (auto& part : body)
      if (car == part.car)
        wanted.emplace(part.slot, part.key);
    // The ordering of catalog records controls the draw/texture indices.
    for (auto& piece : c.tuning().parts().records) {
      auto s = unsigned(piece.slot), key = piece.part_name_hash;
      if (!wanted.count({s, key}) ||
          c.tuning().find_part(car, s, key) != &piece)
        continue;
      emit(s, key);
      table << s << " " << key << "\n";
      wanted.erase({s, key});
    }
    table.close();
    if (!table || !wanted.empty())
      throw runtime_error("incomplete catalog");
    StockFrameInputs src;
    need(read_car_frame_inputs(root, assets, src, false, error));
    StockFrame raw;
    need(prepare_race_car_frame(src, root, stock_car_request(car),
                                stock_car_skin(car), raw, error, true));
    filesystem::create_directory("lamps");
    for (auto& v : raw.textures.textures)
      for (string k : {"KIT00", "STYLE01", "STYLE02", "STYLE03", "STYLE04"})
        for (string mat : {"", "_GLASS"})
          for (string suffix :
               {"_LEFT", "_RIGHT", "_CENTRE", "_CENTER", "_OFF", "_ON"}) {
            if (v.hash ==
                bin_hash(car + "_" + k + "_BRAKELIGHT" + mat + suffix)) {
              const auto file = "lamps/" + k + mat + suffix + "." +
                                to_string(v.width) + "x" + to_string(v.height) +
                                ".rgba";
              size_t bytes = size_t(v.width) * v.height * 4;
              if (!bytes || bytes > v.rgba.size())
                throw runtime_error(file);
              if (!ofstream(file, ios::binary)
                       .write((char*)v.rgba.data(), bytes))
                throw runtime_error(file);
            }
          }
  } else
    return 2;
  cout << car << " " << mode << " complete" << endl;
  return 0;
} catch (exception& e) {
  cerr << "ERROR " << e.what() << endl;
  return 1;
}
