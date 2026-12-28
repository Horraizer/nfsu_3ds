#pragma once
#include "nfsu/career.h"

namespace nfsu {
// One writable career per session. The validated on-disk revision travels
// separately from editable profile copies and from read-only menu probes.
class CareerSaveSession {
    std::filesystem::path base_;
    std::string revision_;
    bool read(const std::filesystem::path&,const CareerCatalog&,CareerProfile&,std::string&,bool checked);
    friend bool load_career(const std::filesystem::path&,const CareerCatalog&,CareerProfile&,std::string&);
    bool write(const std::filesystem::path&,const CareerCatalog&,const CareerProfile&,std::string&,bool checked);
    friend bool save_career(const std::filesystem::path&,const CareerCatalog&,const CareerProfile&,std::string&);
public:
    // A selected profile must already exist, even for the prologue.
    bool load(const std::filesystem::path& path,const CareerCatalog& catalog,CareerProfile& profile,std::string& error) {
        return read(path,catalog,profile,error,true);
    }
    bool save(const std::filesystem::path& path,const CareerCatalog& catalog,const CareerProfile& profile,std::string& error) {
        return write(path,catalog,profile,error,true);
    }
};
}
