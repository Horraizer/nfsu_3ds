#pragma once
// RaceRun::start uses the same human shift windows. Career and AI stay at 1.
constexpr float playerDragScale(bool quick,unsigned difficulty){
 return !quick?1.F:difficulty==0?3.F:difficulty==1?1.5F:1.F;
}
