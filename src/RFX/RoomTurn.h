#pragma once
#include <algorithm>
#include <cmath>
#include "VrPoseMath.h"

namespace CleanVR {
struct RoomTurn {
    float torso=0,head=0,hands=0;
    bool valid=false,pairValid=false;
    static float Arc(float a){return std::remainder(a,6.28318530718f);}
    void Sample(const Mat& h,bool trackedPair,Vec left,Vec right,bool followGlances,float referenceYaw){
        const Vec f=Row(h,2),span=Sub(right,left);
        // The right axis also gives a heading when looking straight up/down.
        const float facing=std::hypot(f.x,f.z)>.30f?std::atan2(f.x,f.z):std::atan2(-h.m[0][2],h.m[0][0]);
        const bool havePair=trackedPair&&std::hypot(span.x,span.z)>.12f;
        const float bearing=havePair?std::atan2(-span.z,span.x):0.f;
        if(!valid){torso=followGlances?facing:referenceYaw;valid=true;}
        else if(havePair&&pairValid){
            // A room turn rotates the headset and the hand-to-hand vector
            // together. The vector may run across the hips or along a rifle.
            const float look=Arc(facing-head),swing=Arc(bearing-hands);
            if(look*swing>0)torso=Arc(torso+std::copysign(std::min(std::abs(look),std::abs(swing)),look));
        }
        if(followGlances){
            const float error=Arc(facing-torso),neck=.523598776f;
            if(std::abs(error)>neck)torso=Arc(facing-std::copysign(neck,error));
        }
        head=facing;hands=bearing;pairValid=havePair;
    }
};
}
