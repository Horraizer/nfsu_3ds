// Offline ETC1 encoder for the fixed frontend camera. ETC1 individual
// mode with both partitions, least squared error and PICA 8x8 tiling.
#include <algorithm>
#include <array>
#include <fstream>
#include <cstdint>
#include <climits>
using namespace std;
using U=uint64_t;
static constexpr int tables[8][4]={
 {2,8,-2,-8},{5,17,-5,-17},{9,29,-9,-29},{13,42,-13,-42},
 {18,60,-18,-60},{24,80,-24,-80},{33,106,-33,-106},{47,183,-47,-183}};
static unsigned char image[240][400][3];
static U encode(int x,int y){
 int best=INT_MAX;U finalBlock=0;
 for(int flip=0;flip<2;flip++){
  U block=U(flip)<<32;
  int total=0;
  for(int part=0;part<2;part++){
   int col[3]={};int rgb[8][3];int ind[8];
   for(int j=0;j<8;j++){
    int a=j/4+part*2,b=j%4;
    int dx=flip?b:a,dy=flip?a:b;
    ind[j]=dx*4+dy;
    for(int c=0;c<3;c++)col[c]+=(rgb[j][c]=image[y+dy][x+dx][c]);
   }
   int least=INT_MAX;U word=0;
   for(int shift:{0,-8,8}){
    int base[3];U bits=0;
    for(int c=0;c<3;c++){
     int q=clamp((col[c]+68+8*shift)/136,0,15);
     bits|=U(q)<<(60-8*c-4*part);base[c]=q*17;
    }
    for(int table=0;table<8;table++){
     int error=0;U result=bits|(U(table)<<(37-3*part));
     int palette[4][3];
     for(int k=0;k<4;k++)for(int c=0;c<3;c++)palette[k][c]=clamp(base[c]+tables[table][k],0,255);
     for(int j=0;j<8;j++){
      int u=INT_MAX,choice=0;
      for(int k=0;k<4;k++){
       int d=0;
       for(int c=0;c<3;c++){int diff=palette[k][c]-rgb[j][c];d+=diff*diff;}
       if(d<u){u=d;choice=k;}
      }
      error+=u;
      if(error>=least)break;
      result|=(U(choice&1)|(U(choice>>1)<<16))<<ind[j];
     }
     if(error<least){least=error;word=result;}
    }
   }
   block|=word;total+=least;
  }
  if(total<best){finalBlock=block;best=total;}
 }
 return finalBlock;
}
void encode_etc() {
    ifstream input("sky.rgb",ios::binary);
    ofstream out("romfs/eddie.etc",ios::binary);
    input.exceptions(ios::failbit | ios::badbit);
    out.exceptions(ios::failbit | ios::badbit);
    for (int i=0; i<183; ++i) {
        input.read(reinterpret_cast<char*>(image),sizeof image);
        for (int y=0; y<240; y+=8) for (int x=0; x<400; x+=8) {
            for (int k=0; k<4; ++k) {
                U b=encode(x+(k&1)*4,y+(k>>1)*4);
                out.write(reinterpret_cast<const char*>(&b),sizeof b);
            }
        }
    }
    out.close();
}
