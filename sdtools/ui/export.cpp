#include "nfsu/frontend.h"
#include "nfsu/frontend_sfx.h"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace std;
using namespace nfsu;
using Bytes = vector<unsigned char>;
void export_hud(const filesystem::path&);
void export_frontend(const filesystem::path&);
void export_room(const filesystem::path&);
void export_skyline(const filesystem::path&);
void encode_etc();

// The game blits a rotated BGR image, then patches only the small region
// touched by the moving indicator. Every caption shares one animation.
static void loading(const filesystem::path& root) {
    constexpr int W=400, H=240;
    int x0=W, x1=0, y0=H, y1=0;
    vector<Bytes> frames;
    for (int tip : {0,2,3,4,5,6,7,8,9,11,14,15,16,19,20}) {
        RaceLoadingArt art;
        string error;
        if (!art.load(root,error,tip)) throw runtime_error(error);
        Bytes rgba(W*H*4);
        for (int m=0; m<(tip ? 1 : 61); ++m) {
            int k=m/20, l=m%20;
            double t=(400*k+(l ? 380+l : 0)+.25)/1200.;
            art.draw({rgba.data(),W,H,W*4},t);
            Bytes screen(W*H*3);
            for (int x=0; x<W; ++x) for (int y=0; y<H; ++y) {
                int i=(x*H+y)*3;
                for (int c=0; c<3; ++c)
                    screen[i+c]=rgba[((H-1-y)*W+x)*4+2-c];
                if (m && !equal(screen.data()+i,screen.data()+i+3,frames.front().data()+i)) {
                    x0=min(x0,x); x1=max(x1,x+1);
                    y0=min(y0,y); y1=max(y1,y+1);
                }
            }
            if (!m) {
                ofstream page("romfs/loading/page"+to_string(tip)+".bgr",ios::binary);
                page.exceptions(ios::failbit | ios::badbit);
                page.write(reinterpret_cast<const char*>(screen.data()),screen.size());
                page.close();
            }
            if (!tip) frames.push_back(move(screen));
        }
    }
    if (x1<=x0 || y1<=y0) throw runtime_error("Loading indicator did not move");
    ofstream file("romfs/loading/motion.bin",ios::binary);
    file.exceptions(ios::failbit | ios::badbit);
    int32_t bounds[]={x0,x1,y0,y1};
    file.write(reinterpret_cast<const char*>(bounds),sizeof bounds);
    for (const auto& frame : frames) for (int x=x0; x<x1; ++x)
        file.write(reinterpret_cast<const char*>(frame.data()+3*(x*H+y0)),(y1-y0)*3);
    file.close();
}

static void menu(const filesystem::path& root) {
    using namespace nfsu::audio;
    FrontendSfx checked;
    string error;
    if (!checked.load(root,error)) throw runtime_error(error);
    ifstream input(root/"Sound/GLOBAL/FE_COMMON_MB.abk",ios::binary);
    Bytes bytes(istreambuf_iterator<char>(input),{});
    auto bank=parse_abk(bytes);
    ofstream out("romfs/menu.dat",ios::binary);
    out.exceptions(ios::failbit | ios::badbit);
    for (int index : {0,1,4,5,2,3,10}) {
        auto& sample=bank.samples.at(bank.entries.at(index).value-1);
        Bytes block;
        decode_bank_sample(bytes,sample,[&](const uint8_t* p,size_t n) {
            block.insert(block.end(),p,p+n);
        });
        if (sample.channels!=1 || block.size()!=sample.frames*2 || block.empty())
            throw runtime_error("Invalid menu cue");
        while (block.size()%4) block.push_back(0);
        uint32_t header[]={unsigned(sample.rate),unsigned(block.size())};
        out.write(reinterpret_cast<const char*>(header),sizeof header);
        out.write(reinterpret_cast<const char*>(block.data()),block.size());
    }
    out.close();
}

int main(int argc,char** argv) try {
    if (argc==2 && string(argv[1])=="--encode") {
        encode_etc();
        return 0;
    }
    if (argc!=3) return 2;
    const filesystem::path root=argv[2];
    if (string(argv[1])=="--render") {
        export_skyline(root);
        return 0;
    }
    if (string(argv[1])!="--extract") return 2;
    cout<<"Exporting instruments and menu cues"<<endl;
    export_hud(root);
    menu(root);
    cout<<"Exporting loading pages, event cards, icons and covers"<<endl;
    loading(root);
    export_frontend(root);
    export_room(root);
    return 0;
} catch (const exception& error) {
    cerr<<"UI conversion failed: "<<error.what()<<endl;
    return 1;
}
