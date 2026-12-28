#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>
#include "nfsu/career.h"
#include "nfsu/frontend_preset.h"
using namespace std;
using namespace nfsu;
struct Film {
  const char* car;
  unsigned key, offset, size, bytes, remap;
  bool style = false;
};
static constexpr Film films[] = {
#include "../../films33.inc"
#include "../../films46.inc"
};
int main(int argc, char** argv) try {
  if (argc != 2)
    return 2;
  set<pair<string, unsigned>> wanted;
  for (const auto& film : films)
    wanted.emplace(film.car, film.key);
  filesystem::path root = argv[1];
  string err;
  CareerCatalog catalog;
  if (!catalog.load(root, err))
    throw runtime_error(err);
  const auto& tune = catalog.tuning();
  const auto& db = tune.parts();
  ifstream g(root / "Global/GLOBALB.BUN", ios::binary);
  vector<unsigned char> globals(istreambuf_iterator<char>(g), {});

  for (auto& vehicle : catalog.cars()) {
    const string& car = vehicle.name;
    auto path = root / "CARS" / car / "VINYLS.BIN";
    vector<unsigned char> bytes;
    auto pack = load_texture_pack_set(path, bytes);
    SkinInputSource source{
        &bytes, {}, SkinSourceKind::car_vinyls, path.string()};
    for (auto& p : pack.packs)
      source.packs.push_back(&p);
    cout << car << " packs=" << source.packs.size() << endl;
    unsigned count = 0;
    ofstream out(car + ".bin", ios::binary);
    InstalledPartSelection parts;
    for (auto& p : db.records)
      if (p.slot == 30 && tune.find_part(car, 30, p.part_name_hash) == &p) {
        parts.records[30] = p.index;
        break;
      }
    // Both film tables reference vinyl layer zero. Keep only the records
    // consumed by the runtime, even if the PC catalogs contain extra entries.
    for (auto& p : db.records)
      if (p.slot == 31 && tune.find_part(car, 31, p.part_name_hash) == &p) {
        if (!wanted.count({car, p.part_name_hash}))
          continue;
        parts.records[31] = p.index;
        BodySkinSelection sel;
        if (!resolve_frontend_preset_skin(globals, car, db, parts, sel, err))
          throw runtime_error(err);
        sel.width = sel.height = 512;
        sel.doorline.reset();
        if (!sel.vinyl_layers[0])
          throw runtime_error("missing layer");
        AssembledSkinInputs inputs;
        if (!assemble_body_skin_inputs(sel, {source}, {}, inputs, err)) {
          cerr << "skipped " << car << " " << p.part_name_hash << " " << err
               << endl;
          continue;
        }
        auto a = inputs.layer_storage(0);
        if (!a || a->source32.size() != 262144 || a->mask32.size() != 262144) {
          cerr << "empty " << car << " " << p.part_name_hash << endl;
          continue;
        }
        // Encode transparent runs as skips and constant pixels as fills.
        vector<uint32_t> stream, src(262144);
        for (unsigned i = 0; i < src.size(); i++) {
          auto alpha = a->mask32[i] & 255;
          src[i] = alpha ? ((min(128u, alpha) << 24) |
                            (skin_swap_lane02(a->source32[i]) & 0xffffff))
                         : 0;
        }
        unsigned used = 0;
        for (unsigned i = 0; i < src.size();) {
          unsigned j = i + 1;
          while (j < src.size() && src[j] == src[i])
            ++j;
          if (!src[i])
            stream.push_back(j - i);
          else if (j - i >= 3) {
            stream.push_back((1u << 30) | (j - i));
            stream.push_back(src[i]);
            used += j - i;
          } else {
            while (j < src.size() && src[j] &&
                   (j + 2 >= src.size() || src[j] != src[j + 1] ||
                    src[j] != src[j + 2]))
              ++j;
            stream.push_back((2u << 30) | (j - i));
            stream.insert(stream.end(), src.begin() + i, src.begin() + j);
            used += j - i;
          }
          i = j;
        }
        if (!used) {
          cerr << "blank " << car << " " << p.part_name_hash << endl;
          continue;
        }
        const unsigned meta[] = {p.part_name_hash, unsigned(stream.size()),
                                 unsigned(sel.vinyl_layers[0]->remap)};
        out.write((const char*)meta, sizeof(meta));
        out.write((const char*)stream.data(), 4 * stream.size());
        if (!out)
          throw runtime_error("writing vinyls for " + car);
        wanted.erase({car, p.part_name_hash});
        ++count;
      }
    cout << car << " layers=" << count << " size=" << out.tellp() << endl;
  }
  if (!wanted.empty())
    throw runtime_error("incomplete vinyl set");
  return 0;
} catch (exception& e) {
  cerr << e.what() << endl;
  return 1;
}
