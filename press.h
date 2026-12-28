#pragma once
#include "nfsu/career_magazine_menu.h"
#include "nfsu/career_profiles.h"
#include <fstream>
struct PressText {
 std::array<std::string,27> titles{},tasks{};
 bool load(const std::filesystem::path& path){
  if(!titles[0].empty())return true;
  std::ifstream f(path,std::ios::binary|std::ios::ate);
  if(!f||f.tellg()<24||f.tellg()>4*1024*1024)return false;
  std::vector<unsigned char> bytes(size_t(f.tellg()));
  f.seekg(0);
  if(!f.read(reinterpret_cast<char*>(bytes.data()),bytes.size()))return false;
  auto word=[&](size_t i){
   return unsigned(bytes[i])|(unsigned(bytes[i+1])<<8)|(unsigned(bytes[i+2])<<16)|(unsigned(bytes[i+3])<<24);
  };
  size_t n=word(12),index=word(16),start=word(20);
  if(index>bytes.size()-8||start>bytes.size()-8)return false;
  index+=8;start+=8;
  if(n>(bytes.size()-index)/8)return false;
  auto find=[&](unsigned key)->std::string{
   for(size_t i=index;i<index+8*n;i+=8)if(word(i)==key){
    auto offset=word(i+4);if(offset>=bytes.size()-start)break;
    std::string s;
    for(size_t j=start+offset;j<bytes.size()&&s.size()<512;++j){
     auto c=bytes[j];if(!c)return s;
     if(c>=32&&c<127)s+=char(c);else if(!s.empty()&&s.back()!=' ')s+=' ';
    }
    break;
   }
   return {};
  };
  bool ok=true;
  for(unsigned i=0;i<titles.size();++i){
   titles[i]=find(nfsu::career_magazine_title_key(i));
   tasks[i]=find(nfsu::career_magazine_description_key(i));
   ok=ok&&!titles[i].empty()&&!tasks[i].empty();
  }
  return ok;
 }
};
static std::string plusName(nfsu::CareerProfiles& profiles,std::string& error){
 std::vector<nfsu::CareerProfileEntry> all;unsigned active=0;
 if(!profiles.list(all,active,error))return {};
 for(unsigned i=1;i<1000000;i++){
  auto key="NG+"+std::to_string(i);
  bool used=false;
  for(const auto& row:all){
   auto s=row.name;
   for(auto& c:s)if(c>='a'&&c<='z')c=char(c-'a'+'A');
   if(s==key){used=true;break;}
  }
  if(!used)return key;
 }
 error="No free profile names";return {};
}
