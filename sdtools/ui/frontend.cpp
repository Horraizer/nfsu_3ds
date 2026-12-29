// The port keeps the retail language and texture readers private. Include
// the host source with the 3DS control hint supplied by prepare.py.
#include "frontend_3ds.cpp"
#include <iostream>
#include <set>

namespace {
using namespace nfsu;
using namespace std;
using Bytes = vector<unsigned char>;

Bytes image(const filesystem::path& file) {
    RaceTableLimits limits;
    limits.max_file_size = 32*1024*1024;
    limits.max_image_size = 64*1024*1024;
    Bytes data;
    vector<RaceTableIssue> issues;
    if (!load_race_image(file, data, issues, limits))
        throw runtime_error("Could not read " + file.string());
    return data;
}

// Match the runtime league order, including every tournament round.
// No map textures or prebuilt event files are needed for this table.
void cards(const filesystem::path& root, const CareerCatalog& catalog) {
    const auto lang = image(root/"Languages/English.bin");
    ofstream out("romfs/racecards.bin", ios::binary);
    out.exceptions(ios::failbit | ios::badbit);
    auto label = [&](const string& key) {
        auto value = career_language(lang, bin_hash(key), "");
        char text[240]{};
        if (value.empty() || value.size() >= sizeof text)
            throw runtime_error("Invalid event label " + key);
        memcpy(text, value.data(), value.size());
        out.write(text, sizeof text);
    };
    for (unsigned event=1; event<=kCareerLastEvent; ++event) {
        if (!is_supported_event(event)) continue;
        const auto* row = find_race_event(catalog.events(), event);
        if (!row) throw runtime_error("Missing event " + to_string(event));
        string key = "EVENT_" + to_string(event);
        for (unsigned i=0; i<row->races.size(); ++i) {
            uint32_t id = event>=14 ? 200+4*event+i :
                          (event==6 || event==9) ? 10*event+i : event;
            out.write(reinterpret_cast<const char*>(&id), sizeof id);
            label(key + "_TITLE");
            label("TRACK_NAME_" + to_string(row->races[i].track));
            label(key + "_DESCRIPTION");
        }
    }
    out.close();
}

void symbols(const filesystem::path& root, const CareerCatalog& catalog) {
    // Walk a temporary profile in memory to discover icons by their retail
    // keys, including nested customization pages. No profile is saved.
    CareerProfile profile;
    string error;
    if (!catalog.intro_won(profile,error) || !catalog.movie_finished(profile,error) ||
        !catalog.buy(profile,0,error) || !catalog.movie_finished(profile,error))
        throw runtime_error(error);
    profile.bank = 50000;
    profile.customization_seen = true;
    profile.page = CareerPage::garage;
    for (int i=1; i<=5; ++i) profile.status[i] = kEventStatusWon;
    set<unsigned> keys;
    CareerGarage garage;
    garage.reset(catalog,profile);
    auto walk = [&](auto&& self, const CareerGarage& parent, int depth) -> void {
        if (depth>6) return;
        for (unsigned i=0; i<parent.entries().size(); ++i) {
            auto entry = parent.entries()[i];
            if (entry.icon) keys.insert(entry.icon);
            if (!entry.available) continue;
            auto page = parent;
            auto copy = profile;
            page.move(-1000);
            page.move(i);
            bool paid = false;
            if (page.accept(catalog,copy,paid,error) && !paid &&
                page.dialog()==GarageDialog::none && page.page()!=parent.page() &&
                page.page()!=GaragePage::colors)
                self(self,page,depth+1);
        }
    };
    walk(walk,garage,0);
    for (const auto& car : catalog.starters())
        keys.insert(bin_hash("CARSELECT_MANUFACTURER_"+car.brand));

    auto frontend = image(root/"FrontEnd/FrontB.lzc");
    ofstream out("symbols.raw",ios::binary);
    out.exceptions(ios::failbit | ios::badbit);
    for (uint32_t key : keys) {
        Image icon;
        if (!texture(frontend,key,icon,error) || (icon.width!=128 && icon.width!=64) ||
            (icon.height!=64 && icon.height!=32) || icon.rgba.size()!=icon.width*icon.height*4)
            throw runtime_error("Invalid icon " + to_string(key) + " " + error);
        out.write(reinterpret_cast<const char*>(&key),sizeof key);
        // The atlas packer consumes 128x64 and filters to 64x32. A native
        // 64x32 icon already has the target resolution, so repeat its pixels.
        for (unsigned y=0; y<64; ++y) for (unsigned x=0; x<128; ++x) {
            auto i=(y*icon.height/64)*icon.width+x*icon.width/128;
            out.write(reinterpret_cast<const char*>(icon.rgba.data()+4*i),4);
        }
    }
    out.close();
}

// Render each distinct layer on black and white so the packer can recover
// the alpha channel. The live vehicle is drawn between the two layers.
void covers(const filesystem::path& root, const CareerCatalog& catalog) {
    using Key = tuple<unsigned,unsigned,unsigned>;
    map<Key,CareerMagazineRecipe> items;
    string error;
    for (unsigned i=0; i<27; ++i) {
        uint32_t seed = i;
        for (unsigned n=0; n<8192; ++n, seed+=7919) {
            CareerMagazineRecipe r;
            if (!catalog.magazines().make(CareerMagazineCatalog::key(i),seed,r,error))
                throw runtime_error(error);
            auto& old = items[{r.background,r.front,r.chick}];
            if (old.key && old.caption!=r.caption)
                throw runtime_error("Ambiguous cover caption");
            old = r;
        }
    }
    FrontendArt art;
    if (!art.load(root,error,false)) throw runtime_error(error);
    filesystem::create_directory("covers");
    set<string> saved;
    for (const auto& [key,recipe] : items) {
        auto [back,front,person] = key;
        string id[] = {to_string(back),to_string(front)+"-"+to_string(person)};
        if (saved.count(id[0]) && saved.count(id[1])) continue;
        if (!art.load_magazine(root,recipe,error)) throw runtime_error(error);
        for (int side=0; side<2; ++side) {
            if (!saved.insert(id[side]).second) continue;
            ofstream out("covers/"+id[side]+".raw",ios::binary);
            out.exceptions(ios::failbit | ios::badbit);
            for (int background : {255,0}) {
                Bytes pixels(320*240*4,background);
                for (size_t i=3; i<pixels.size(); i+=4) pixels[i]=255;
                art.draw_magazine({pixels.data(),320,240,320*4},recipe,"CIVIC",side==0);
                out.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());
            }
            out.close();
        }
    }
}
} // namespace

void export_frontend(const std::filesystem::path& root) {
    nfsu::CareerCatalog catalog;
    std::string error;
    if (!catalog.load(root,error)) throw std::runtime_error(error);
    cards(root,catalog);
    symbols(root,catalog);
    covers(root,catalog);
}
