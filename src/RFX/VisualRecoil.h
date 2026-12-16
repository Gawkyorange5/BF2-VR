#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace CleanVR { namespace WeaponRecoil {
struct Kick {float pitch=0,yaw=0,back=0;};
// Copied native graph, integrated in the same reverse order as +209170.
// The engine adds these signed degree increments to soldier look each tick.
// Never retain pointers into a weapon/template after the shot callback.
struct Curve {
    static constexpr unsigned Capacity=128;
    float position[Capacity]{};unsigned count=0;float stepMs=0,peak=0;
    bool Read(const float* native,unsigned n,float step){
        *this={};
        if(!native||n<1||n>Capacity||!std::isfinite(step)||step<.005f||step>.1f)return false;
        // Native getter ignores index zero and reads n-1..1, then returns 0.
        for(unsigned i=1;i<n;++i){
            const float v=native[n-i];
            if(!std::isfinite(v)||std::abs(v)>10000.f){*this={};return false;}
            position[i]=position[i-1]-v;peak=std::max(peak,std::abs(position[i]));
        }
        count=n;stepMs=step*1000.f;
        if(peak>0)for(unsigned i=1;i<count;++i)position[i]/=peak;
        return true;
    }
    float Slope(unsigned i)const{
        if(i==0||i+1>=count)return 0;
        const float a=position[i]-position[i-1],b=position[i+1]-position[i];
        return a*b>0?2*a*b/(a+b):0; // monotone Hermite; no overshoot at reversal
    }
    float Weight(float ms)const{
        if(!count||ms<0||!std::isfinite(ms)||peak==0)return 0;
        const float frame=ms/stepMs;
        if(frame>=count-1){
            // Native no-return graphs and interrupted residuals cannot leave
            // the gun permanently displaced from the real controller.
            const float t=(ms-(count-1)*stepMs)/220.f;
            return t>=1?0:position[count-1]*(1-t*t*(3-2*t));
        }
        const unsigned i=unsigned(frame);const float t=frame-i,t2=t*t,t3=t2*t;
        return (2*t3-3*t2+1)*position[i]+(t3-2*t2+t)*Slope(i)+
            (-2*t3+3*t2)*position[i+1]+(t3-t2)*Slope(i+1);
    }
};
struct Motion {
    static constexpr unsigned Capacity=64;
    struct Event {std::uint64_t time=0;float pitch=0,yaw=0;Curve curve{};};
    Event events[Capacity]{};unsigned cursor=0;
    void Add(std::uint64_t now,float pitch,float yaw,const Curve& curve={}){
        if(!now||!std::isfinite(pitch)||!std::isfinite(yaw)||std::abs(pitch)>45||std::abs(yaw)>45)return;
        if(pitch==0&&yaw==0)return;
        events[cursor++%Capacity]={now,pitch,yaw,curve};
    }
    Kick Sample(std::uint64_t now)const{
        Kick k{};
        for(const auto& e:events){
            if(!e.time||now<e.time)continue;
            const float ms=float(now-e.time);float weight=0;
            if(e.curve.count){
                // Stronger VR presentation: preserve raw per-shot/ADS ratios,
                // native signed shape and large authored excursions. Keep a
                // small-curve weapon at least as readable as the old raw kick.
                // This gain/floor and the final caps are VR tuning, not a claim
                // of exact flatscreen camera amplitude or gameplay alteration.
                weight=2.f*std::max(1.f,std::min(3.f,e.curve.peak))*e.curve.Weight(ms);
            }else if(ms<600){
                const float x=ms/35.f;weight=2.f*x*std::exp(1.f-x);
            }
            k.pitch+=e.pitch*weight;k.yaw+=e.yaw*weight;
            // Rearward punch remains per shot even while a long native angular
            // recovery overlaps automatic fire; it must not become a held shove.
            const float x=ms/35.f,punch=ms<600?2.f*x*std::exp(1.f-x):0;
            if(!e.curve.count||e.curve.peak>0)
                k.back+=(std::abs(e.pitch)+std::abs(e.yaw)*.25f)*.006f*punch;
        }
        k.pitch=std::max(-10.f,std::min(10.f,k.pitch));k.yaw=std::max(-6.f,std::min(6.f,k.yaw));
        k.back=std::min(.04f,k.back);return k;
    }
};
// Successful projectile + actual native random draw, either callback order.
// Same-tick pellet confirmations cannot duplicate an event.
struct Events {
    struct Entry {
        std::uintptr_t weapon=0;unsigned frame=0;std::uint64_t time=0;
        bool confirmed=false;unsigned count=0;float pitch[8]{},yaw[8]{};Curve curve[8]{};
    } entries[8]{};unsigned cursor=0;Motion motion{};
    Entry& Find(std::uintptr_t weapon,unsigned frame,std::uint64_t now){
        for(auto& e:entries)if(e.weapon==weapon&&e.frame==frame&&now>=e.time&&now-e.time<=150)return e;
        Entry& e=entries[cursor++%8];e={};e.weapon=weapon;e.frame=frame;e.time=now;return e;
    }
    void Confirm(std::uintptr_t weapon,unsigned frame,std::uint64_t now){
        if(!weapon||!now)return;auto& e=Find(weapon,frame,now);
        if(e.confirmed)return;e.confirmed=true;
        for(unsigned i=0;i<e.count;++i)motion.Add(now,e.pitch[i],e.yaw[i],e.curve[i]);e.count=0;
    }
    void Native(std::uintptr_t weapon,unsigned frame,std::uint64_t now,float pitch,float yaw,const Curve& curve={}){
        if(!weapon||!now||!std::isfinite(pitch)||!std::isfinite(yaw)||std::abs(pitch)>45||std::abs(yaw)>45)return;
        auto& e=Find(weapon,frame,now);
        if(e.confirmed)motion.Add(now,pitch,yaw,curve);
        else if(e.count<8){e.pitch[e.count]=pitch;e.yaw[e.count]=yaw;e.curve[e.count++]=curve;}
    }
};
}}
