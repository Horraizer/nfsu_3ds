// Use the same deterministic serialization as the starting grid and roads.
#include "nfsu/posix_file_system.h"
#include "nfsu/race_gpu_scene.h"
#include <cstdio>
#include <stdexcept>
#include "../field/world_pack.h"
using namespace nfsu;
namespace fs=std::filesystem;
int main(int argc,char**argv) try {
 if(argc!=2) return 1;
 std::string err;
 auto ok=[&](bool t){if(!t)throw std::runtime_error(err);};
 fs::path root=argv[1];
 auto gpu=std::make_unique<RaceGpuScene>();
 auto run=std::make_unique<RaceRun>();
 auto frame=std::make_unique<RaceGpuFrame>();
 gpu->set_sky(false);
 ok(gpu->set_original_draw_distance(true));
 ok(gpu->load(posix_file_system(),root,err,nullptr,nullptr,false,false,true));
 ok(run->set_steering(RaceSteering::recovered_predicate0,err));
 ok(run->set_free_drive(true,err));
 ok(run->prepare_metadata(root,err));
 ok(run->start(root,gpu->track(),err));
 auto& session=run->session();
 auto course=session.course();auto spec=session.spec();auto& c=course.world.collision;
 printf("polys=%zu cells=%zu indices=%zu nodes=%zu support=%zu spec=%zu start=%g %g %g %g %g mass=%g\n",
 c.polygons.size(),c.cells.size(),c.indices.size(),c.nodes.size(),course.support_faces.size(),sizeof(spec),
 course.start.ground.x,course.start.ground.y,course.start.ground.z,course.start.heading,course.start.speed,spec.handling.mass);
 printf("objects %zu routes %zu zones %zu nodes %zu markers %zu\n",course.world_objects.size(),course.track.paths.size(),course.track.zones.size(),course.track.nodes.size(),course.track.markers.size());
 auto f=fopen("romfs/contact.bin","wb");if(!f)return 4;
 auto good=square::transfer<true>(f,course,spec);auto status=fclose(f);
 printf("pack=%d bytes=%zu\n",int(good&&status==0),size_t(fs::file_size("romfs/contact.bin")));
 auto g=fopen("romfs/world.bin","wb");if(!g)return 5;
 RaceProps props;ok(props.load(root,err,course.name,1003,0));
 bool done=RaceWorldContactProbe::scenery<true>(g,course)&&RaceWorldContactProbe::props<true>(g,props);
 status|=fclose(g);
 printf("world done=%d count=%zu bytes=%zu\n",int(done),props.objects().size(),size_t(fs::file_size("romfs/world.bin")));
 return !done||!good||status;
} catch(const std::exception& e){printf("pack error %s\n",e.what());return 3;}
