#include <set>
#include "nfsu/career.h"
#include "nfsu/frontend_sfx.h"
#include <iostream>
#include <fstream>
#include <vector>
#include <stdexcept>
#include <algorithm>
int main(int argc,char** argv)try{
 using namespace nfsu;
 if(argc!=2)return 2;
 CareerCatalog catalog;std::string err;
 if(!catalog.load(argv[1],err))throw std::runtime_error(err);
 auto msg=catalog.media(1);
 if(!msg)return 3;
 std::cout<<"briefing speech "<<msg->speech<<" by "<<msg->sender<<"\n";
 std::set<int> lines{65,66,72};for(int e=1;e<=113;++e)if(e!=85&&catalog.media(e))lines.insert(catalog.media(e)->speech);
 for(int id:lines){
  if(id<0)continue;
  audio::FrontendSpeech line;
  if(!line.play(argv[1],id,err))throw std::runtime_error(err);
  static_assert(audio::kOutputRate==48000);
  std::vector<int16_t> samples;
  for(unsigned i=0;i<45000&&line.active();++i){
   int16_t stereo[128]={};
   line.mix(stereo,64);
   for(int j=0;j<128;j+=4)samples.push_back((stereo[j]+stereo[j+1]+stereo[j+2]+stereo[j+3])/4);
  }
  auto peak=*std::max_element(samples.begin(),samples.end());
  if(line.active()||samples.empty()||peak<30||samples.size()*2>448*1024)return 4;
  std::string name="romfs/line"+std::to_string(id)+".pcm";
  std::ofstream output(name,std::ios::binary);
  output.write(reinterpret_cast<const char*>(samples.data()),samples.size()*2);
  output.close();if(!output)return 5;
  std::cout<<name<<" samples="<<samples.size()<<" peak="<<peak<<"\n";
 }
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
