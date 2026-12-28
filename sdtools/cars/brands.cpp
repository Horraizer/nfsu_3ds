#include <map>
// Offline access to the same language and UI texture readers used by the port.
#include <cstdio>
#include <iostream>
#include "frontend.cpp"
int main(int argc, char** argv) try {
  using namespace nfsu;
  if (argc != 2)
    return 2;
  std::filesystem::path root = argv[1];
  std::vector<RaceTableIssue> problems;
  CareerCatalog catalog;
  std::string error;
  if (!catalog.load(root, error))
    throw std::runtime_error(error);
  auto need = [&](bool good) {
    if (!good)
      throw std::runtime_error(error);
  };
  using namespace std;
  std::map<unsigned, std::string> keys;
  for (auto& car : catalog.cars())
    keys.emplace(bin_hash("CARSELECT_MANUFACTURER_" + car.brand), car.name);
  ofstream f("symbols.raw", ios::binary);
  for (auto name : {"FrontEnd/FrontB.lzc"}) {
    RaceTableLimits limits;
    limits.max_file_size = 32 * 1024 * 1024;
    limits.max_image_size = 64 * 1024 * 1024;
    vector<unsigned char> buf;
    problems.clear();
    need(load_race_image(root / name, buf, problems, limits));
    UiTextureBank bank(buf);
    cout << name << " need " << keys.size() << endl;
    for (auto it = keys.begin(); it != keys.end();) {
      Image img;
      error.clear();
      if (!bank.read(it->first, img, error)) {
        ++it;
        continue;
      }
      unsigned meta[3] = {it->first, unsigned(img.width), unsigned(img.height)};
      cout << meta[0] << " " << img.width << "x" << img.height << " "
           << it->second << endl;
      f.write((char*)meta, 12);
      f.write((char*)img.rgba.data(), img.rgba.size());
      it = keys.erase(it);
    }
  }
  if (!keys.empty())
    throw runtime_error("missing brand");
  auto badge = bmw_trade_badge();
  unsigned meta[3] = {0xdbf9fe26, 64, 64};
  f.write((char*)meta, 12);
  f.write((char*)badge.rgba.data(), badge.rgba.size());
  f.close();
  return f ? 0 : 2;
} catch (std::exception& e) {
  std::cerr << e.what() << std::endl;
  return 1;
}
