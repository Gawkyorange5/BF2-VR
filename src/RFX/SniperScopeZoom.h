#pragma once
#include "VrPoseMath.h"
#include <cmath>
#include <algorithm>
#include <initializer_list>

namespace CleanVR { namespace ScopeZoom {
inline float Next(float current){
    for(float value:{2.f,4.f,6.f,8.f})if(current<value-.001f)return value;
    return 2.f;
}
inline bool NearScope(Vec hand,Vec rear,Vec front){
    const Vec axis=Sub(front,rear);const float length=Dot(axis,axis);
    if(!std::isfinite(length)||length<.00001f)return false;
    const float t=std::max(0.f,std::min(1.f,Dot(Sub(hand,rear),axis)/length));
    return Length(Sub(hand,Add(rear,Scale(axis,t))))<=.12f;
}
struct Input {
    bool armed=false,down=false,consumed=false;
    std::uint64_t origin=0,tick=0;
    // Return only a fresh press, never arrival at the optic with a held
    // trigger. A consumed press remains blocked until a tracked release.
    bool Press(bool valid,bool allowed,bool nearOptic,float trigger,std::uint64_t frameOrigin,std::uint64_t time){
        if(!valid||!std::isfinite(trigger)){armed=down=false;return false;}
        if(!tick||origin!=frameOrigin||time<tick||time-tick>200)armed=down=false;
        origin=frameOrigin;tick=time;
        const bool next=trigger>(down?.40f:.55f),edge=next&&!down&&armed;down=next;
        if(trigger<.40f){armed=true;consumed=false;}else if(next)armed=false;
        if(edge&&allowed&&nearOptic){consumed=true;return true;}
        return false;
    }
};
}}
