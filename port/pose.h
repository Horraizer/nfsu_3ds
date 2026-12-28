// The concurrent solver can change all live cars. Publish values only.
// Keep their original precision and evaluate wheel travel only for drawn parts.
struct VehicleImage {
 nfsu::VehicleVec3 position{};
 nfsu::VehicleQuat orientation{};
 double steer_angle=0;
 uint64_t step=0;
 struct Wheel {double compression;};
 Wheel wheels[4]{};
 void read(const nfsu::VehicleState& s){
  position=s.position;orientation=s.orientation;steer_angle=s.steer_angle;step=s.step;
  for(unsigned i=0;i<4;i++)wheels[i].compression=s.wheels[i].compression;
 }
};
struct ModelImage {
 struct Wheel {decltype(nfsu::VehicleWheelGeometry::vertical) vertical;};
 struct {
  decltype(nfsu::VehicleHandling::centre_of_mass) centre_of_mass;
  decltype(nfsu::VehicleHandling::struts) struts;
  Wheel wheels[4];
 } handling;
 void read(const nfsu::VehicleSpec& spec){
  auto& h=spec.handling;
  handling.centre_of_mass=h.centre_of_mass;
  handling.struts=h.struts;
  for(unsigned i=0;i<4;i++)handling.wheels[i].vertical=h.wheels[i].vertical;
 }
};
