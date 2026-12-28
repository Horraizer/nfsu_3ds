#pragma once
#include "pilot.h"
#include "turns.h"
// A separate guide keeps assisted steering out of the visibility
// index, the physical course and the input path used for manual play.
struct LineGuide {
 RouteView lane;
#ifdef SAMPLE_LANE
 float limit=37,curve=42,aim=.51f,gain=2.3f;
#endif
 float stalled=0,settle=0,escape=0,obstacle=0,shift=0;
 float anchorX=0,anchorY=0,stationary=0;
 unsigned previous=0,recoveries=0;
 void resetRecovery(){stationary=stalled=settle=escape=obstacle=shift=0;previous=recoveries=0;}
 void build(const RouteView& source,bool reverse,float offset){
  resetRecovery();lane=source;lane.near=0;
  auto& points=lane.path;
  if(reverse){
   std::reverse(points.begin(),points.end());
   float end=points.front().s;
   for(auto& p:points)p.s=end-p.s;
  }
  if(!offset)return;
  for(size_t i=2;i+2<points.size();++i){
   const auto& a=source.path[i-2];const auto& b=source.path[i+2];
   float dx=b.x-a.x,dy=b.y-a.y;
   float side=offset*std::clamp((points[i].s-600.f)/150,0.f,1.f)/std::max(.001f,hypotf(dx,dy));
   points[i].x+=dy*side;points[i].y-=dx*side;
  }
 }
 // Offset only the optional X driver, never track, rival or human geometry.
 void passingLine(unsigned track,bool reverse){
  if(!((track==1102&&reverse)||(track==1005&&!reverse)))return;
  auto& points=lane.path;
  auto source=points;
  for(unsigned i=2;i+2<points.size();i++){
   float q=source[i].s;
   auto section=[&](float a,float b){return std::clamp(std::min(q-a+60,b+60-q)/60,0.f,1.f);};
   float side=track==1102?-6*section(690,950)-6*section(1350,1930)+10*section(2820,3350):-3*section(2000,2300);
   float x=source[i+2].x-source[i-2].x,y=source[i+2].y-source[i-2].y;
   points[i].x+=side*y/std::max(.01f,hypotf(x,y));
   points[i].y-=side*x/std::max(.01f,hypotf(x,y));
  }
 }
 void prepareLane(const square::Drive& d){
  const auto& s=d.session->course().route.spline;
  if(s.count!=37||s.reverse||s.open)return;
  auto& path=lane.path;
  auto original=std::move(path);path.clear();lane.near=0;
  size_t anchor=0;
  float z=d.state().position.z;
  for(int i=0;i<37*64;i++){
   float t=i/64.f,p[3],v[3];
   nfsu::evaluate_track_path(s,t,0,p);
   nfsu::evaluate_track_path(s,t,1,v);
   float side=0;
   for(size_t j=1;j<std::size(kCircuit1006ForwardLanes);j++){
    const auto& a=kCircuit1006ForwardLanes[j-1];const auto& b=kCircuit1006ForwardLanes[j];
    if(t<=b[0]){side=a[1]+(b[1]-a[1])*(t-a[0])/(b[0]-a[0]);break;}
   }
   side/=std::max(1.f,hypotf(v[0],v[1]));
   float best=1.e10f;
   auto test=[&](size_t k){
    auto& q=original[k];float x=p[0]-square::ox-q.x,y=p[1]-square::oy-q.y;
    float cost=x*x+y*y;if(cost<best){best=cost;anchor=k;z=q.z;}
   };
   for(size_t k=anchor,end=anchor+6;k<end;++k)test(k%original.size());
   if(best>36)for(size_t k=0;k<original.size();++k)test(k);
   Way w{p[0]-side*v[1]-square::ox,p[1]+side*v[0]-square::oy,z,0};
   if(!path.empty()){
    auto& prev=path.back();
    float len=hypotf(w.x-prev.x,w.y-prev.y);if(len<.65f)continue;
    w.s=prev.s+len;
   }
   path.push_back(w);
  }
  lane.looplen=path.back().s+hypotf(path.front().x-path.back().x,path.front().y-path.back().y);
 }
 nfsu::GamepadFrame sample(const square::Drive& d,float cruise){
  lane.refresh(d,true);
  const auto& s=*d.session;
  if(previous+1!=d.frame||s.timing().stage!=nfsu::RaceStage::racing)resetRecovery();
  previous=d.frame;
  if(s.timing().stage!=nfsu::RaceStage::racing)return testDrive(lane,cruise,40,.47f,2.4f,0);
  // The X driver may press the normal reset button after a sustained
  // stop. RaceSession applies its own eligibility and recovery delay.
  const float dt=std::clamp(float(s.world_frame_seconds()),.001f,.2f);
  if(settle>0)settle-=dt;
  stalled=lane.car.speed<1.25f&&settle<=0?stalled+dt:0.f;
  // Wheel speed fluctuates when pinned to a wall. Also check displacement
  // over a sustained interval, only for the optional controller.
  float dx=lane.car.x-anchorX,dy=lane.car.y-anchorY;
  if(settle>0||stationary==0.f||dx*dx+dy*dy>2.25f){
   anchorX=lane.car.x;anchorY=lane.car.y;stationary=settle>0?0.f:dt;
  }else stationary+=dt;
  if((stalled>2.f||stationary>2.5f)&&recoveries<6){
   auto f=square::pad(0,false,false);
   f.pads[0].buttons|=nfsu::gamepad_button_bit(nfsu::GamepadButton::select);
   // A straight retry would steer into the same obstacle.
   auto target=lane.at(lane.progress),ahead=lane.at(lane.progress+10.f);
   float side=(lane.car.x-target.x)*(ahead.y-target.y)-(lane.car.y-target.y)*(ahead.x-target.x);
   if(recoveries&&std::abs(lane.progress-obstacle)<35.f)shift=-shift;
   else shift=side>0?-4.f:4.f;
   obstacle=lane.progress;escape=6.f;
   ++recoveries;stationary=stalled=0;settle=3.f;
   return f;
  }
  if(escape>0.f){
   escape-=dt;
   float bias=std::clamp(std::min(escape,(obstacle+44.f-lane.progress)/20.f),0.f,1.f);
   return testDrive(lane,30.f,35,.54f,2.f,0,shift*bias);
  }
#ifdef SAMPLE_LANE
  return testDrive(lane,std::min(cruise,limit),curve,aim,gain,0);
#else
  // Shorter lookahead on point-to-point roads. The practice driver
  // changes pedal timing and steering only, never the engine model.
  if(d.race.type==nfsu::RaceType::time_trial)return testDrive(lane,39,40,.49f,2.4f,0);
  if(lane.point)return testDrive(lane,35,40,.47f,2.4f,0);
  return testDrive(lane,36,38,.54f,2.5f,0);
#endif
 }
};
