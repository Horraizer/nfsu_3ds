#pragma once
inline unsigned pilotTry=0;
// Test driver. Supply ordinary button samples to an unmodified race session.
inline nfsu::GamepadFrame testDrive(const RouteView& r,float fast,float curve,float ahead,float steerGain,float nos,float shift=0){
 const auto& c=r.car; const auto s=r.progress;
 auto target=r.at(s+std::clamp(5.f+c.speed*ahead,8.f,36.f));
 if(shift!=0.f){
  auto line=r.at(s+std::clamp(5.f+c.speed*ahead,8.f,36.f)-6.f);
  float u=target.x-line.x,v=target.y-line.y;
  float factor=shift/std::max(1.f,std::hypot(u,v));
  target.x+=v*factor;target.y-=u*factor;
 }
 float x=target.x-c.x,y=target.y-c.y;
 float steer=std::clamp((x*c.fy-y*c.fx)*steerGain/std::max(1.f,std::hypot(x,y)),-1.f,1.f);
 auto a=r.at(s+6),b=r.at(s+30),e=r.at(s+58);
 float bend=std::abs((b.x-a.x)*(e.y-b.y)-(b.y-a.y)*(e.x-b.x))/(24*28);
 float targetSpeed=std::clamp(fast-bend*curve-std::abs(steer)*11.f,14.f,fast);
 int axis=std::abs(steer)<.008f?0:int(steer*27000+(steer>0?3000:-3000));
 auto f=square::pad(axis,c.speed<targetSpeed,c.speed>targetSpeed+3);
 if(nos>0&&c.speed>nos&&bend<.12f&&std::abs(steer)<.13f&&c.speed<targetSpeed)
  f.pads[0].buttons|=nfsu::gamepad_button_bit(nfsu::GamepadButton::shoulder_left);
 return f;
}
