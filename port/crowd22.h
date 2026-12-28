#include <array>
#include <cmath>
namespace opening {
// For each bone get a box containing every item in the weighted sum.
// Keep a separate margin for non-unit weights and packed-position rounding.
// Invalid or unexpected input always takes the unfiltered path.
template<class Clip> static bool extent22(Clip& c){
 if(c.bound22.empty()){
  c.bound22.resize(c.skin.size());
  c.mass22=1.f;
  for(const auto& src:c.mesh.vertices){
   float total=0;
   for(unsigned j=0;j<3;++j)if(src.weight[j]!=0){
    if(src.bone[j]>=c.skin.size())return false;
    auto& m=c.bound22[src.bone[j]];
    auto& v=src.vertex;
    m[0]=std::max(m[0],fabsf(v.px));m[1]=std::max(m[1],fabsf(v.pz));m[2]=std::max(m[2],fabsf(v.py));
    total+=fabsf(src.weight[j]);
   }
   c.mass22=std::max(c.mass22,total);
  }
 }
 float r[3]={};
 for(unsigned j=0;j<c.skin.size();++j){
   const auto& a=c.skin[j];const auto& b=c.bound22[j];
   for(unsigned k=0;k<3;k++){
     float z=fabsf(a[12+k])+b[0]*fabsf(a[k])+b[1]*fabsf(a[4+k])+b[2]*fabsf(a[8+k]);
     if(!std::isfinite(z)||z>256)return false;
     r[k]=std::max(z,r[k]);
   }
 }
 for(unsigned k=0;k<3;++k)c.half22[k]=r[k]*c.mass22*1.001f+.04f;
 return true;
}
template<class Clip> static bool outside22(Clip& c,const float* m,float ox,float oy,const float* planes){
 if(!c.safe22)return false;
 float center[]={m[12]-ox,m[13]-oy,m[14]},r[3];
 for(unsigned k=0;k<3;++k){
   r[k]=fabsf(m[k])*c.half22[0]+fabsf(m[4+k])*c.half22[1]+fabsf(m[8+k])*c.half22[2]+.125f;
   if(!(fabsf(center[k])+r[k]<1023.f))return false;
 }
 for(unsigned side=0;side<4;++side){
   auto p=planes+4*side;
   float h=p[3]+.25f;
   for(unsigned k=0;k<3;++k)h+=p[k]*center[k]+fabsf(p[k])*r[k];
   if(h<0)return true;
 }
 return false;
}
}
