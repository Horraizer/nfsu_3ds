#pragma once
#include <algorithm>
#include <cstdint>
#include <iterator>
#include <string>

namespace garage46 {
// Shared archive 41, GLOBALB CarTypeInfo +0x840, stride 0x50, +0x44/+0x48.
// Both axles have identical rises on all 20 cars. garage46_test.cpp checks
// these against the tuning decoder and the channel exceptions against cars.bin.
inline float wheelRise(const std::string& car,unsigned level) {
 if(!level||level>3)return 0;
 struct Entry {const char* name;float rise[3];};
 static const Entry table[]={
  {"240SX",{0.0119000003f,0.0234500002f,0.0350000001f}},
  {"350Z",{0.00680000009f,0.0133999996f,0.0199999996f}},
  {"CELICA",{0.0170000009f,0.0335000008f,0.0500000007f}},
  {"CIVIC",{0.00850000046f,0.0167500004f,0.0250000004f}},
  {"ECLIPSE",{0.0102000004f,0.0200999994f,0.0299999993f}},
  {"FOCUS",{0.0136000002f,0.0267999992f,0.0399999991f}},
  {"GOLF",{0.0110499999f,0.0217749998f,0.0324999988f}},
  {"IMPREZA",{0.0136000002f,0.0267999992f,0.0399999991f}},
  {"INTEGRA",{0.00850000046f,0.0167500004f,0.0250000004f}},
  {"LANCER",{0.0102000004f,0.0200999994f,0.0299999993f}},
  {"MIATA",{0.00850000046f,0.0167500004f,0.0250000004f}},
  {"NEON",{0.0102000004f,0.0200999994f,0.0299999993f}},
  {"PEUGOT",{0.0136000002f,0.0267999992f,0.0399999991f}},
  {"RSX",{0.00850000046f,0.0167500004f,0.0250000004f}},
  {"RX7",{0.0102000004f,0.0200999994f,0.0299999993f}},
  {"S2000",{0.00850000046f,0.0167500004f,0.0250000004f}},
  {"SENTRA",{0.0119000003f,0.0234500002f,0.0350000001f}},
  {"SKYLINE",{0.0102000004f,0.0200999994f,0.0299999993f}},
  {"SUPRA",{0.0102000004f,0.0200999994f,0.0299999993f}},
  {"TIBURON",{0.0136000002f,0.0267999992f,0.0399999991f}},
 };
 for(const auto& r:table)if(car==r.name)return r.rise[level-1];
 return 0;
}

// A finish is usable only when the selected part has a corresponding
// draw channel. Do not reject a saved finish when changing parts or cars.
inline bool paintable(unsigned slot,unsigned engine,std::uint32_t wing,std::uint32_t tip) {
 if(slot==37)return engine==2||engine==3;
 if(slot==40)return tip==2055419871u||tip==1724189888u;
 if(slot!=38)return true;
 static const std::uint32_t fixedWings[]={
  13043697u,46426960u,72933708u,104223782u,114228337u,173284400u,
  193341981u,241085777u,261143358u,417630943u,472401824u,485432320u,
  497605327u,1131981282u,1302632281u,1344072024u,1424020026u,1511360444u,
  1530880339u,1573102382u,1578131076u,1579161821u,1640903759u,1645932453u,
  1699762763u,1770430051u,1967356146u,2035157523u,2058536231u,2126337608u,
  2307776942u,2313608935u,2387081807u,2426714273u,2451917776u,2494515650u,
  2513939247u,2519719153u,2529975638u,2533996828u,2758285790u,2952057704u,
  3256944730u,3298384473u,3324746107u,3366185850u,3378332475u,3446133852u,
  3485192788u,3489404595u,3552994165u,3654075212u,3711603291u,3721876589u,
  3724742500u,3792543877u,3852015291u,3913757229u,
 };
 return wing&&!std::binary_search(std::begin(fixedWings),std::end(fixedWings),wing);
}
}
