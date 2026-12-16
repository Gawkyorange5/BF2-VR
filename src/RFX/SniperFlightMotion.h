#pragma once
#include "VrPoseMath.h"
#include <algorithm>
#include <cmath>

namespace CleanVR { namespace SniperMotion {
// A render pose at the native accumulator's fractional simulation time.
// BF2's current physical sample is held between fixed steps. Advance only
// through that unfinished step, never by wall time or an unbounded forecast.
struct Track {
    Vec physical{},velocity{};
    std::uint64_t tick=0;
    bool ready=false,continuous=false;
};
// A visual contact waits for native physics to either finish the shot or
// actually continue past it. It never declares a hit or changes damage.
struct Contact {
    Vec point{},from{},direction{};
    std::uint64_t tick=0;
    bool active=false;
};
inline bool Velocity(Vec v){const float speed=Length(v);return std::isfinite(speed)&&speed<=2500.f;}
inline Vec Sample(Track& s,Vec physical,Vec launchVelocity,std::uint64_t tick,float step,float fraction){
    if(!std::isfinite(step+fraction)||step<.01f||step>.05f||fraction<0||fraction>1||!Velocity(launchVelocity)){
        s={};return physical;
    }
    if(!s.ready||tick<s.tick){s={};s.velocity=launchVelocity;s.ready=true;}
    else if(tick>s.tick){
        const auto steps=tick-s.tick;
        if(steps<=8){
            const Vec velocity=Scale(Sub(physical,s.physical),1.f/(step*float(steps)));
            if(Velocity(velocity))s.velocity=velocity;else{s={};return physical;}
        }else{s={};return physical;}
    }else if(Length(Sub(physical,s.physical))>.001f){
        // Some projectile implementations already update continuously. Do
        // not add a second layer of prediction to those native positions.
        s.continuous=true;
    }
    s.physical=physical;s.tick=tick;
    return s.continuous?physical:Add(physical,Scale(s.velocity,step*fraction));
}
}}
