#pragma once
#include "VrPoseMath.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace CleanVR { namespace ToySoldiers {
inline bool UnitVehicleFrame(Mat& pose,float& size){
    size=Length(Row(pose,0));
    if(!std::isfinite(size)||size<.045f||size>20.1f)return false;
    for(int i=0;i<3;++i)
        for(int j=0;j<3;++j)pose.m[i][j]/=size;
    return Rigid(pose);
}

struct VehicleRoot {const char* name;int group;unsigned mods=7;};
static constexpr VehicleRoot vehicleRoots[]={
#include "ToyVehicleRoots.inl"
};
} }
