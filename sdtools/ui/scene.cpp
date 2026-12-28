// Access the host scene loader here so the room retains its real draw
// order, material flags, texture payloads and per-corner attributes.
#include "frontend_scene.cpp"
#include <fstream>
#include <iostream>

using namespace std;
using namespace nfsu;

void export_room(const filesystem::path& root) {
    PreparedCarScene room,capture,floor,sprites;
    vector<MeshMarker> marks;
    StockFrame body;
    RenderOptions options;
    string error;
    if (!load_scene_assets(root,400,240,room,body,options,error,nullptr,
                           &capture,&floor,&sprites,&marks,"MIATA"))
        throw runtime_error(error);
    ofstream out("tunnel.raw",ios::binary);
    out.exceptions(ios::failbit | ios::badbit);
    auto write=[&](const void* data,size_t n){out.write(static_cast<const char*>(data),n);};
    for (const auto& d : room.draws) {
        if (!d.drawable || d.binding!=BindingKind::resolved) continue;
        const auto& mesh=room.meshes.at(d.mesh);
        const auto& texture=room.textures.at(d.texture);
        uint32_t meta[]={unsigned(texture.width),unsigned(texture.height),
                         unsigned(texture.alpha_test_mode),unsigned(texture.alpha_blend_mode),
                         unsigned(texture.payload().size()),unsigned(d.index_count),unsigned(d.mesh)};
        write(meta,sizeof meta);
        write(texture.payload().data(),texture.payload().size());
        for (unsigned i=d.first_index; i<d.first_index+d.index_count; ++i) {
            const auto& tri=mesh.triangles.at(i/3);
            const auto& v=mesh.vertices.at(i%3==0 ? tri.a : i%3==1 ? tri.b : tri.c);
            float xyzuv[]={v.px,v.py,v.pz,v.u,v.v};
            write(xyzuv,sizeof xyzuv);
            write(v.color,4);
        }
    }
    out.close();
}

// Rebuild the fixed-camera menu loop from the software reference renderer.
// Keep the native aspect ratio until the crop in prepare.py.
void export_skyline(const filesystem::path& root) {
    string error;
    vector<unsigned char> rgba;
    FrontendGpuScene scene;
    if (!scene.load(root,1280,720,error)) throw runtime_error(error);
    ofstream out("skyline.rgba",ios::binary);
    out.exceptions(ios::failbit | ios::badbit);
    for (unsigned i=0; i<183; ++i) {
        if (!scene.frame(i ? .04f : 0.f,160*i,error) ||
            !scene.render_reference(rgba,error) || rgba.size()!=1280*720*4)
            throw runtime_error("Menu loop frame " + to_string(i) + " " + error);
        out.write(reinterpret_cast<const char*>(rgba.data()),rgba.size());
        if (i%30==0) cout<<"Rendering menu frame "<<i+1<<"/183"<<endl;
    }
    out.close();
}
