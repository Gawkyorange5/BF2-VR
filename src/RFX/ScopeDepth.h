#pragma once
#include "VrPoseMath.h"
#include <algorithm>

namespace CleanVR {
// Subtract world origins before rotation. Multiplying two full world matrices
// loses the sub-millimetre clearance between glass and lens far from origin.
inline Mat ScopeRelative(const Mat& object,const Mat& eye){
    Mat out=Identity();
    for(int i=0;i<3;++i)for(int j=0;j<3;++j)out.m[i][j]=Dot(Row(object,i),Row(eye,j));
    const Vec delta=Sub(Position(object),Position(eye));
    SetPosition(out,{Dot(delta,Row(eye,0)),Dot(delta,Row(eye,1)),Dot(delta,Row(eye,2))});
    return out;
}
inline float ScopeOverlayDepth(float eyeZ,const Mat& projection){
    // A depth-only 1.5mm allowance separates the overlay from native glass.
    // XY, aperture, UV, optical zero and magnification remain at the measured
    // surface. Keep depth testing/writes-off: hands and nearer housing occlude.
    const float z=std::max(.001f,eyeZ-.0015f);
    return std::max(0.f,std::min(1.f,projection.m[2][2]+projection.m[3][2]/z));
}
}
