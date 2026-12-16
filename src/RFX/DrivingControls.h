#pragma once
#include "VrPoseMath.h"
#include <algorithm>
#include <cmath>

namespace CleanVR { namespace DrivingControls {
inline float Bound(float v,float lo,float hi){return std::max(lo,std::min(hi,v));}
inline float Pedal(float v){return std::isfinite(v)?Bound((v-.08f)/.92f,0.f,1.f):0.f;}
// One hand turns around the native pivot; two hands define a virtual wheel
// through their connecting line. All points/bases are in hull space, so
// vehicle motion cannot steer. New grips capture offsets without snapping.
struct Grip {
    bool armed=false,held=false,angleValid=false,pointValid=false,deltaValid=false;
    float angle=0,delta=0;Vec point{};
};
struct Wheel {
    Grip hands[2]{};float steer=0,pairAngle=0;bool pairValid=false;
    bool Update(int h,bool tracked,float squeeze,Vec point,Vec contact,Vec center,Vec axis,Vec zero,float fullLock,bool weaponOwnsGrip=false,float grabRadius=.18f){
        auto& g=hands[h];
        if(weaponOwnsGrip){g={};return false;}
        g.pointValid=g.deltaValid=false;g.delta=0;
        if(std::isfinite(squeeze)&&squeeze<.4f){g.armed=true;g.held=false;g.angleValid=false;return false;}
        // A brief pose loss freezes steering. Only releasing grip unlatches;
        // menus, focus, recenter and seat changes still reset the whole state.
        if(!tracked||!std::isfinite(squeeze)||!std::isfinite(point.x+point.y+point.z)){g.angleValid=false;return false;}
        g.point=point;g.pointValid=true;
        const Vec radial=Sub(point,center),flat=Sub(radial,Scale(axis,Dot(radial,axis)));
        if(Length(flat)<.045f){g.angleValid=false;return false;}
        const float angle=std::atan2(Dot(Cross(zero,Unit(flat)),axis),Dot(zero,Unit(flat)));
        bool grabbed=false;
        if(!g.held&&squeeze>.65f&&g.armed&&Length(Sub(point,contact))<grabRadius){
            g.armed=false;
            g.held=true;g.angle=angle;g.angleValid=true;grabbed=true;
        }
        if(g.held){
            const float delta=std::remainder(angle-g.angle,6.283185307f);
            g.deltaValid=g.angleValid&&std::abs(delta)<.8f;
            if(g.deltaValid)g.delta=delta;
            g.angle=angle;g.angleValid=true;
        }
        return grabbed;
    }
    bool Resolve(Vec axis,Vec zero,float fullLock){
        const int count=int(hands[0].held)+int(hands[1].held);
        if(!count){steer=0;pairValid=false;return false;}
        float delta=0;int usable=0;
        for(const auto& h:hands)if(h.held&&h.deltaValid){delta+=h.delta;++usable;}
        if(usable)delta/=usable;
        // Two hands define one virtual wheel. Their connecting line rotates
        // without changing sensitivity when both hands drift off the mesh's
        // pivot. Averaging two pivot angles loses most of that rotation.
        bool paired=false;
        if(count==2&&hands[0].pointValid&&hands[1].pointValid){
            const Vec span=Sub(hands[1].point,hands[0].point);
            const Vec flat=Sub(span,Scale(axis,Dot(span,axis)));
            if(Length(flat)>.12f){
                const Vec direction=Unit(flat);
                const float angle=std::atan2(Dot(Cross(zero,direction),axis),Dot(zero,direction));
                if(pairValid){
                    const float turn=std::remainder(angle-pairAngle,6.283185307f);
                    delta=std::abs(turn)<.8f?turn:0;
                }
                pairAngle=angle;paired=true;
            }
        }
        pairValid=paired;
        // One shared accumulator, clamped once. Invalid hands contribute no
        // stale steering value. A new/recovered pair only captures a baseline;
        // the existing valid hand continues without a snap or a dead frame.
        if(std::isfinite(fullLock)&&std::abs(fullLock)>.01f)steer=Bound(steer+delta/fullLock,-1.f,1.f);
        return true;
    }
};
}}
