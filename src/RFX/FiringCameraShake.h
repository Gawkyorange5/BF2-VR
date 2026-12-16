#pragma once
#include "CombatFeedback.h"
#include "VrPoseMath.h"

namespace CleanVR { namespace FiringShake {
struct Kick {float pitch=0,yaw=0;}; // radians; no roll or gameplay recoil
struct Motion {
    struct Event {CombatFeedback::Tick tick=0;float sign=1;bool mounted=false;};
    Event events[32]{};unsigned cursor=0;
    CombatFeedback::Shots shots{};
    CombatFeedback::Tick lastSample=0;
    bool Observe(std::uintptr_t weapon,CombatFeedback::Tick now,bool mounted){
        if(!shots.Observe(weapon,now,mounted).ms)return false;
        // Own deterministic sequence; never consume BF2's random generator.
        const float sign=(cursor&1)?-1.f:1.f;
        events[cursor++%32]={now,sign,mounted};return true;
    }
    Kick Sample(CombatFeedback::Tick now,float percent){
        if(!now||(lastSample&&now<lastSample)||!std::isfinite(percent)||percent<=0){*this={};return {};}
        lastSample=now;Kick out{};
        for(auto& e:events){
            if(!e.tick||now<e.tick)continue;
            const float age=float(now-e.tick)*.001f,duration=e.mounted?.22f:.18f;
            if(age>=duration){e={};continue;}
            const float attack=std::min(1.f,age/.012f),decay=1-age/duration;
            const float envelope=attack*attack*(3-2*attack)*decay*decay*decay;
            const float gain=envelope*(e.mounted?1.4f:1.f)*.01745329252f;
            out.pitch+=std::sin(age*6.283185307f*11.f)*.9f*gain;
            out.yaw+=std::sin(age*6.283185307f*13.f)*.45f*gain*e.sign;
        }
        // Automatic fire cannot accumulate into a drifting view. Slider gain
        // applies after the bound so its response remains linear under fire.
        const float size=std::hypot(out.pitch,out.yaw),limit=1.2f*.01745329252f;
        const float gain=std::min(100.f,percent)*.01f*(size>limit?limit/size:1.f);
        out.pitch*=gain;out.yaw*=gain;return out;
    }
};
inline Mat Apply(const Mat& eye,const Mat& head,Kick kick){
    if((kick.pitch==0&&kick.yaw==0)||!std::isfinite(kick.pitch+kick.yaw)||!Rigid(eye)||!Rigid(head))return eye;
    Mat pitch=Identity();const float c=std::cos(kick.pitch),s=std::sin(kick.pitch);
    pitch.m[1][1]=c;pitch.m[1][2]=s;pitch.m[2][1]=-s;pitch.m[2][2]=c;
    Mat basis=head;SetPosition(basis,{0,0,0});
    const Mat rotation=Mul(Inverse(basis),Mul(Mul(pitch,Yaw(kick.yaw)),basis));
    Mat result=Mul(eye,rotation);
    // Rotate the stereo pair about the live head center. Subtract world
    // origins first to retain precision on large maps; never change XR poses.
    SetPosition(result,Add(Position(head),Direction(Sub(Position(eye),Position(head)),rotation)));
    return result;
}
}}
