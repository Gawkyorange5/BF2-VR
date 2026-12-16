#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace CleanVR { namespace CombatFeedback {
using Tick=std::uint64_t;
struct Pulse {float strength=0;unsigned ms=0;bool damage=false;};
inline Pulse Strength(Pulse p,float percent){
    if(!std::isfinite(percent))percent=100;
    if(percent==100)return p; // bit-for-bit accepted r171 default pulse
    p.strength=std::min(1.f,p.strength*std::max(0.f,std::min(250.f,percent))*.01f);
    if(p.strength<=0)p={};
    return p;
}
inline bool Recent(Tick now,Tick then,Tick age){return then&&now>=then&&now-then<=age;}
inline void Merge(Pulse& into,const Pulse& p){
    if(p.strength<=0||!p.ms)return;
    if(p.damage!=into.damage){if(p.damage||into.strength==0)into=p;return;}
    into.strength=std::max(into.strength,p.strength);into.ms=std::max(into.ms,p.ms);
}
// Fixed capacity: no heap traffic on BF2's native firing path. Pellets and
// simultaneous barrels share a pulse, but alternating weapons retain cadence.
struct Shots {
    struct Entry {std::uintptr_t weapon=0;Tick tick=0;};Entry entries[8]{};
    unsigned cursor=0;
    Pulse Observe(std::uintptr_t weapon,Tick now,bool vehicle){
        if(!weapon||!now)return {};
        Entry* entry=nullptr;
        for(auto& e:entries)if(e.weapon==weapon){entry=&e;break;}
        if(!entry){entry=&entries[cursor++%8];*entry={weapon,0};}
        if(Recent(now,entry->tick,12))return {};
        const Tick interval=Recent(now,entry->tick,2000)?now-entry->tick:0;
        entry->tick=now;
        const bool rapid=interval&&interval<160;
        Pulse p{vehicle?(rapid?.38f:.65f):(rapid?.34f:.48f),vehicle?(rapid?24u:65u):(rapid?22u:38u),false};
        // Leave a gap even with very fast guns, rather than an endless buzz.
        if(interval)p.ms=std::min(p.ms,std::max(6u,unsigned(interval/2)));
        return p;
    }
};
struct Damage {
    std::uintptr_t root=0,identity=0,armor=0;float previous=0,maximum=0,pending=0;
    Tick tick=0,lastPulse=0;
    Pulse Observe(std::uintptr_t r,std::uintptr_t id,std::uintptr_t a,float health,float maxHealth,Tick now,bool enabled){
        if(!enabled||!r||!id||!a||!now||!std::isfinite(health)||!std::isfinite(maxHealth)||
            maxHealth<=0||maxHealth>1e8f||health<0||health>maxHealth*1.01f){*this={};return {};}
        if(r!=root||id!=identity||a!=armor||maxHealth!=maximum||!Recent(now,tick,250)){
            root=r;identity=id;armor=a;previous=health;maximum=maxHealth;pending=0;tick=now;lastPulse=0;return {};
        }
        // Repairs reset accumulation; never count their later return to normal
        // as an impact. Ignore sub-float-precision noise, accumulate small hits.
        const float loss=(previous-health)/maxHealth;
        previous=health;tick=now;
        if(loss<0){pending=0;return {};}
        if(loss>1e-6f)pending=std::min(1.f,pending+loss);
        if(pending<.0005f||Recent(now,lastPulse,180))return {};
        const float amount=pending;pending=0;lastPulse=now;
        return {std::min(.9f,.32f+amount*2.2f),unsigned(std::min(170.f,85.f+amount*250.f)),true};
    }
};
// All existing interaction calls keep precedence. Damage has precedence over
// recoil. Each pulse is finite; no rumble loop or sleeping worker is started.
struct Priority {
    Tick until[2]{};unsigned level[2]{};
    bool Accept(int hand,unsigned priority,Tick now,unsigned ms){
        if(hand<0||hand>1)return false;
        if(now<until[hand]&&priority<level[hand])return false;
        until[hand]=now+std::min(ms,250u);level[hand]=priority;return true;
    }
};
}}
