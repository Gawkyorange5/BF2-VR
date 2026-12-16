#pragma once
#include "VrPoseMath.h"
#include "SniperIntro.h"
namespace CleanVR { namespace SniperAir {
inline float Ease(float t){t=std::max(0.f,std::min(1.f,t));return t*t*(3.f-2.f*t);}
// Shared by both eyes. Translation only; the base orientation, headset
// tracking, projectile trajectory and simulation speed are unchanged.
inline Mat Camera(const Mat& base,float seconds,bool cinematic){
    if(!std::isfinite(seconds)||seconds<=0)return base;
    const float start=cinematic?SniperIntro::DurationSeconds:0.f;
    const float fade=Ease((seconds-start)/.35f);
    Mat result=base;
    const Vec offset=Add(Scale(Row(base,0),.0028f*std::sin(seconds*15.7f)),
                         Scale(Row(base,1),.0018f*std::sin(seconds*20.3f)));
    SetPosition(result,Add(Position(base),Scale(offset,fade)));return result;
}
constexpr unsigned TrailSegments=24;
constexpr float TrailLength=.80f;
inline float VisibleLength(float travelled){return std::max(0.f,std::min(TrailLength,travelled-.025f));}
inline Vec TrailPoint(unsigned strand,float t,float seconds,float length){
    const float radius=.003f+.014f*t;
    const float phase=t*9.f-seconds*3.f+strand*3.1415926536f;
    return {radius*std::cos(phase),radius*std::sin(phase),-.025f-length*t};
}
inline float TrailAlpha(float t){return .17f*Ease(t/.10f)*(1.f-Ease((t-.12f)/.88f));}
inline float FlashOpacity(float seconds){
    if(seconds<0||!std::isfinite(seconds)||seconds>=.55f)return 0;
    return 1.f-Ease((seconds-.12f)/.43f);
}
}}
