#pragma once
#include "VrPoseMath.h"

namespace CleanVR { namespace ToySoldiers {
inline float Factor(float preset) {
    if (preset == 1) return .25f;
    if (preset == 2) return .10f;
    if (preset == 3) return .05f;
    return 1.f;
}
// Stick and keyboard travel are independent of physical room-scale steps.
inline float TravelFactor(float size,float speedPreset,bool roomStep){
    if(roomStep||speedPreset==2.f)return size;
    return speedPreset==1.f?.5f:1.f;
}
struct Frame {
    Vec feet{};
    float size = 1.f;

    Mat Camera(Mat pose) const {
        if (size != 1.f)
            SetPosition(pose, Add(feet, Scale(Sub(Position(pose), feet), size)));
        return pose;
    }
    Mat Mesh(Mat world) const {
        if (size == 1.f) return world;
        world = Camera(world);
        for (int axis = 0; axis < 3; ++axis)
            for (int component = 0; component < 3; ++component)
                world.m[axis][component] *= size;
        return world;
    }
};
struct ContactSweep {
    Vec from, motion;
    float radius;
};
// Express the moving soldier sphere in the vehicle mesh's authored metres.
// Shrink the prediction margin at the start, retaining actual tick travel.
inline ContactSweep VehicleContactSweep(Frame vehicle,float soldierSize,float feetY,
        Vec from,Vec motion,float radius,float extensionRatio){
    const float inverseSize=1.f/vehicle.size;
    Vec end=Add(from,motion);
    end.y=feetY+(end.y-feetY)*soldierSize;
    const float length=Length(motion);
    if(length>0&&soldierSize!=1.f){
        const float extension=.5f*radius*extensionRatio;
        const float margin=extension<length?extension:length;
        motion=Scale(motion,1.f-(1.f-soldierSize)*margin/length);
    }
    return {Add(vehicle.feet,Scale(Sub(Sub(end,motion),vehicle.feet),inverseSize)),
        Scale(motion,inverseSize),radius*soldierSize*inverseSize};
}
} }
