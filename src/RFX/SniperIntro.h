#pragma once
#include "VrPoseMath.h"
#include <algorithm>
#include <cmath>
namespace CleanVR { namespace SniperIntro {
constexpr float HoldSeconds=.45f,DurationSeconds=1.50f;
inline float Progress(float seconds){
    const float t=std::max(0.f,std::min(1.f,(seconds-HoldSeconds)/(DurationSeconds-HoldSeconds)));
    return t*t*(3.f-2.f*t);
}
inline Mat Pose(const Mat& rail,Vec launch,const Mat& follow,float seconds){
    if(seconds>=DurationSeconds)return follow;
    const Vec right=Row(rail,0),forward=Row(rail,2);
    const Vec start=Add(launch,Add(Scale(right,.9f),Scale(forward,1.6f)));
    const Vec soldier=Sub(launch,Scale(forward,.85f));
    Mat front=Facing(Identity(),Sub(soldier,start));SetPosition(front,start);
    // Shortest-arc rigid interpolation avoids the singularity caused by
    // linearly blending almost-opposite look vectors. Both endpoints have
    // zero transition velocity; live bullet translation remains continuous.
    return BlendRigidPose(front,follow,Progress(seconds));
}
}}
