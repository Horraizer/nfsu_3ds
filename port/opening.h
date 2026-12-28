#pragma once
#include "nfsu/start_crowd.h"
#include "nfsu/race_run.h"
#include <vector>
namespace opening {
struct PixelMap {unsigned id,w,h;std::vector<unsigned short> pixels;};
struct Person {
 unsigned tex,first,count;
 unsigned start=0,end=0;
 bool visible=false;
 short lo[3]{},hi[3]{};
};
struct Vertex {short x,y,z,w,u,v;unsigned color;};
struct Starter {
 std::unique_ptr<nfsu::StartCrowd> crowd;
 std::vector<PixelMap> paint;
 std::vector<Person> parts;
 std::vector<unsigned short> indices;
 std::vector<Vertex> vertices;
 unsigned id=0;
 bool load(const std::filesystem::path&,nfsu::RaceSession&,unsigned,unsigned,unsigned,std::string&);
 bool begin(nfsu::RaceSession&,std::string&,unsigned);
 void frame(const nfsu::RaceSession&,float,float);
 unsigned pack22(float,float,const float*);
};
}
