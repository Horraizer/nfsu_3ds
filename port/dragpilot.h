#pragma once
// Assist sends the same throttle and upshift buttons as the player.
struct DragPilot {
 unsigned last=0,lane=0;
 nfsu::GamepadFrame sample(const square::Drive& d){
  const auto& s=*d.session;
  const auto& c=s.car();
  bool go=s.timing().go_valid;
  float rpm=s.drag_upshift_rpm();
  if(!(rpm>1000))rpm=.96f*s.spec().handling.redline_rpm;
  auto f=square::pad(0,go||c.engine_rpm<s.spec().handling.redline_rpm*.62f,false);
  if(go&&c.gear>=2&&c.engine_rpm>=rpm-40&&d.frame>=last+27){
    last=d.frame;
    f.pads[0].buttons|=nfsu::gamepad_button_bit(nfsu::GamepadButton::shoulder_right);
  }
  if(go&&d.frame>=lane+60&&s.traffic()){
   auto car=square::pose(c);
   float ahead[3]={200,200,200};
   auto consider=[&](const auto& other){
    float x=other.position.x-c.position.x,y=other.position.y-c.position.y;
    float side=x*car.fy-y*car.fx,dist=x*car.fx+y*car.fy;
    if(dist< -10||dist>125||fabsf(other.position.z-c.position.z)>5.f) return;
    for(int i=-1;i<=1;++i)if(fabsf(side-i*3.6f)<2.6f)ahead[i+1]=std::min(ahead[i+1],dist);
   };
   for(const auto& a:s.traffic()->actors())if(a.active)consider(a.car);
   for(unsigned i=0;i<s.rival_count();++i)consider(s.rival(i).car());
   if(ahead[1]>1&&ahead[1]<std::max(45.f,car.speed*2.4f)){
    int steer=ahead[0]>=ahead[2]?-1:1;
    if(ahead[steer+1]>ahead[1]+10){
     f.pads[0].axes[unsigned(nfsu::GamepadAxis::left_x)]=32767*steer;
     lane=d.frame;
    }
   }
  }
  return f;
 }
};
