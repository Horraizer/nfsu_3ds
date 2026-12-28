#pragma once
#include "motor.h"
#include <vector>
struct Way {float x,y,z,s;};
struct RouteView {
 std::vector<Way> path;
 float looplen=0,progress=0;
 int near=0;
 bool point=false;
 square::Pose car{};
 float wrap(float s)const{
    if(point)return std::clamp(s,0.f,looplen);
    if(s<0)return s+looplen;
    return s>=looplen?s-looplen:s;
 }
 Way at(float s)const{
    s=wrap(s);
    auto q=std::upper_bound(path.begin(),path.end(),s,[](float d,const Way& p){return d<p.s;});
    if(point&&q==path.end())return path.back();
    const auto& a=q==path.begin()?path.front():q[-1];
    const auto& b=q==path.end()?path.front():*q;
    float t=(s-a.s)/std::max(.0001f,(q==path.end()?looplen:b.s)-a.s);
    return {a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t,s};
 }
 void refresh(const square::Drive& sim,bool planar=false){
    car=square::pose(sim.state());
    const int n=path.size();float best=1e10f;int index=near;
    auto test=[&](int j){
        if(point&&j+1==n)return;
        const Way& a=path[j];const Way& b=path[j+1<n?j+1:0];
        float dx=b.x-a.x,dy=b.y-a.y,dz=b.z-a.z;
        float x=car.x-a.x,y=car.y-a.y,z=car.z-a.z;
        // The test guide follows a polyline whose heights may be sampled
        // from an overpass. Keep the horizontal station moving under it.
        if(planar){z=0;dz=0;}
        float u=std::clamp((dx*x+dy*y+dz*z)/std::max(.0001f,dx*dx+dy*dy+dz*dz),0.f,1.f);
        x-=u*dx;y-=u*dy;z-=u*dz;
        float err=x*x+y*y+z*z;
        if(err<best){best=err;index=j;progress=wrap(a.s+u*((j+1<n?b.s:looplen)-a.s));}
    };
    for(int i=near-15;i<=near+15;i++)test(i<0?i+n:(i>=n?i-n:i));
    if(best>400)for(int i=0;i<n;i++)test(i);
    near=index;
 }
 nfsu::GamepadFrame automatic()const{
    auto& c=car;
    auto target=at(progress+std::clamp(5.f+c.speed*.47f,8.f,20.f));
    float x=target.x-c.x,y=target.y-c.y;
    float steer=std::clamp((x*c.fy-y*c.fx)*2.3f/std::max(1.f,std::hypot(x,y)),-1.f,1.f);
    auto a=at(progress+3),b=at(progress+24),e=at(progress+48);
    float swing=std::abs((b.x-a.x)*(e.y-b.y)-(b.y-a.y)*(e.x-b.x))/(21*24);
    float speed=std::clamp(31.f-swing*30.f-std::abs(steer)*9.f,10.f,31.f);
    int axis=std::abs(steer)<.008f?0:int(steer*27000+(steer>0?3000:-3000));
    return square::pad(axis,c.speed<speed,c.speed>speed+2);
 }
};
