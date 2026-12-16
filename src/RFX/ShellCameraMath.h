#pragma once
#include "VrPoseMath.h"
#include <cmath>
#include <algorithm>

namespace CleanVR { namespace ShellCamera {
inline float Ease(float t){t=std::max(0.f,std::min(1.f,t));return t*t*(3.f-2.f*t);}
// The authored offset has no vertical component. The fixed world-up basis
// never inherits projectile spin, ricochet rotation or turret motion.
inline Mat Rail(const Mat& launch){return Level(launch);}
inline Mat Pose(const Mat& rail,Vec launch,Vec shell,float seconds){
    const float travel=Ease(seconds/.10f),spread=Ease(seconds/.18f);
    const Vec anchor=Add(launch,Scale(Sub(shell,launch),travel));
    const Vec right=Row(rail,0),forward=Row(rail,2);
    const Vec offset=Add(Scale(right,.60f+.40f*spread),Scale(forward,-2.f*spread));
    Mat camera=Facing(Identity(),Sub(Scale(forward,3.f),right));
    SetPosition(camera,Add(anchor,offset));return camera;
}
inline bool SampleValid(Vec p,Vec previous,std::uint64_t now,std::uint64_t before,float launchSpeed){
    if(!std::isfinite(p.x+p.y+p.z)||now<before||now-before>250)return false;
    // The game can advance a simulation step between the factory callback
    // and presentation even when GetTickCount64 has not advanced. Wall time
    // alone therefore rejected legitimate first samples. Allow one bounded
    // 50 ms physics/timer phase difference, scaled to the actual shot speed.
    // Keep the old stale/teleport limits; this is not unbounded extrapolation.
    if(!std::isfinite(launchSpeed)||launchSpeed<0||launchSpeed>2500.f)return false;
    return Length(Sub(p,previous))<=5.f+launchSpeed*.05f+2500.f*float(now-before)*.001f;
}
// Use native deletion as end-of-flight, not as proof of a damage event.
// A short stationary tail lets the game's real effect finish in view.
constexpr std::uint64_t MaximumMs=8000,EndHoldMs=300,StaleMs=250;
}}
