#include "nfsu/audio.h"
#include <iostream>
#include <filesystem>
#include <fstream>
#include <vector>
#include <algorithm>
#include <stdexcept>
int main(int argc,char** argv)try{
 using namespace nfsu::audio;
 if(argc!=2)return 2;
 std::ifstream f(std::filesystem::path(argv[1])/"Sound/FE/FE_MB.abk",std::ios::binary);
 std::vector<uint8_t> b(std::istreambuf_iterator<char>(f),{});
 auto bank=parse_abk(b);
 std::ofstream out("romfs/cue32.bin",std::ios::binary);
 for(unsigned index:{25,26}){
  const auto row=std::find_if(bank.samples.begin(),bank.samples.end(),[&](auto& s){return s.index==index;});
  if(row==bank.samples.end())throw std::runtime_error("missing sample");
  auto& s=*row;
  std::vector<uint8_t> pcm;
  decode_bank_sample(b,s,[&](const uint8_t* d,size_t n){pcm.insert(pcm.end(),d,d+n);});
  std::cout<<index<<" "<<s.rate<<" "<<unsigned(s.channels)<<" "<<s.frames<<" "<<pcm.size()<<"\n";
  if(s.channels!=1||pcm.size()!=2*s.frames||pcm.empty()||s.rate>48000||!s.rate||s.frames>100000)return 4;
  uint32_t h[]={unsigned(s.rate),unsigned(s.frames)};
  out.write((char*)h,8);out.write((char*)pcm.data(),pcm.size());
 }
 out.close();
 return out?0:6;
}catch(std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}
