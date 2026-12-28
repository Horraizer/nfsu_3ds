#include "nfsu/frontend_music.h"
#include <fstream>
#include <filesystem>
#include <algorithm>
#include <cstdio>
#include <array>
using namespace nfsu::audio;
int main(int argc,char** argv)try{
 if(argc!=2)return 2;
 auto root=std::filesystem::path(argv[1]);
 std::ifstream f(root/"Sound/STRMBANK/STRM_Music_UG0_MB.abk",std::ios::binary);
 std::vector<std::uint8_t> data((std::istreambuf_iterator<char>(f)),{});
 if(!f.is_open())throw std::runtime_error("missing Music ABK");
 auto b=parse_abk(data);
 std::ifstream stream(root/"SNDSTREAMS/STRM_Music_UG0_MB.ast",std::ios::binary|std::ios::ate);
 auto size=static_cast<std::uint64_t>(stream.tellg());
 std::vector<std::uint64_t> cuts;
 for(auto& e:b.entries)if(e.type==1)cuts.push_back(e.value);
 if(!stream || cuts.size()!=27)throw std::runtime_error("bad AST or music bank");
 std::sort(cuts.begin(),cuts.end());cuts.push_back(size);
 std::vector<Segment> list;
 for(int i=0;i<27;i++)list.push_back(index_ast_segment_by_boundary(stream,cuts.at(i),cuts.at(i+1)));
 auto items=original_music_playlist(b,list,false);
 auto fe=original_music_playlist(b,list,true);
 items.insert(items.end(),fe.begin(),fe.end());
 if(items.size()!=26)throw std::runtime_error("unexpected playlist length");
 std::ofstream out("romfs/trax.bin",std::ios::binary);
 for(auto& s:items){
   std::array<unsigned,7> row{unsigned(s.offset),unsigned(s.end),s.frames,s.rate,s.channels,s.blocks,unsigned(s.codec)};
   out.write((char*)row.data(),sizeof row);
   std::size_t bytes=0;
   decode_ast_segment(stream,s,[&](const std::uint8_t*,size_t count){
     if(!count||count>4096*4||count%4)throw std::runtime_error("3DS music buffer size");
     bytes+=count;
   });
   if(bytes!=4ull*s.frames||s.channels!=2)return 4;
   printf("%u %u %u %zu\n",s.rate,s.channels,s.frames,bytes);
 }
 out.flush();printf("verified %zu songs (race %zu, menu %zu), bank %llu\n",items.size(),items.size()-fe.size(),fe.size(),size);
 return !out;
}catch(const std::exception& e){puts(e.what());return 2;}