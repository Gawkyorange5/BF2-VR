// Native collisions, not visual ray predictions or weak-reference cleanup.
// All eight collision arguments are 32-bit stack values; forward unchanged.
using SniperCollision=bool(__thiscall*)(void*,void*,unsigned,const Vec*,const Vec*,unsigned,unsigned,unsigned,unsigned);
SniperCollision originalSniperCollision=nullptr;
using SniperDamageDispatch=bool(__fastcall*)(void*,void*,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned);
SniperDamageDispatch originalSniperDamageDispatch=nullptr;
// +1E5DA0 is the native damage/death processing entry AFTER friendly-fire
// scaling. Its 17 stack slots include two by-value vectors: preserve the raw
// words and change only the damage float, before native lethal-hit bookkeeping.
using SniperApplyDamage=void(__fastcall*)(void*,void*,float,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned);
SniperApplyDamage originalSniperApplyDamage=nullptr;
bool sniperImpactProfile=false,sniperAssistProfile=false;
bool SniperSoldierObject(void* object){
    if(!sniperImpactProfile||!object||(Value<unsigned>(object,4)&1))return false;
    // Same template type getter used by BF2's own collision filter.
    void* definition=Value<void*>(object,0x14);
    return definition&&Value<void*>(Value<void*>(definition),0x10)==game+0x1F47C0;
}
#include "SniperGlass.inl"
struct SniperAssistShot {
    void* weak=nullptr;void* definition=nullptr;void* owner=nullptr;void* ownerWeak=nullptr;
    ULONGLONG tick=0;
} sniperAssistShots[32];
void PruneSniperAssistShots(){
    if(GetCurrentThreadId()!=shellThread)return;
    const auto now=GetTickCount64();
    const bool enabled=sniperAssistProfile&&Tuning().sniperOneShot&&SniperOffline();
    for(auto& shot:sniperAssistShots)if(shot.weak&&(!enabled||now<shot.tick||now-shot.tick>30000||
        !Value<void*>(shot.weak,4)||Value<void*>(Value<void*>(shot.weak,4),0x14)!=shot.definition||
        Value<void*>(Player(),0xCC)!=shot.ownerWeak||Value<void*>(shot.ownerWeak,4)!=shot.owner)){
        WreckRelease(shot.weak);shot={};
    }
}
void RegisterSniperAssistShot(void* component,void* weapon,void* object){
    if(!sniperAssistProfile||GetCurrentThreadId()!=shellThread||!Tuning().sniperOneShot||!SniperOffline()||
       !component||!weapon||!object||Value<void*>(component,0x0C)!=weapon||!LocalAlive())return;
    ShellContext c{};if(!SniperContext(c)||c.weapon!=weapon||!ShellSeatLive(c))return;
    char gun[80]{},round[80]{};
    if(!VehicleTemplateName(Value<void*>(weapon,0x14),gun)||!ShellProjectileName(Value<void*>(object,0x14),round)||
       !SniperProfileMatches(gun,round))return;
    PruneSniperAssistShots();
    for(const auto& shot:sniperAssistShots)if(shot.weak&&Value<void*>(shot.weak,4)==object)return;
    for(auto& shot:sniperAssistShots){
        if(shot.weak)continue;
        void* weak=ShellRetain(object);if(!weak||Value<void*>(weak,4)!=object){WreckRelease(weak);return;}
        shot={weak,Value<void*>(object,0x14),c.owner,c.ownerWeak,GetTickCount64()};return;
    }
    // Full registry fails closed instead of affecting an untracked shot.
}
bool SniperAssistOwned(void* object){
    if(!sniperAssistProfile||GetCurrentThreadId()!=shellThread||!Tuning().sniperOneShot||!SniperOffline()||!object)return false;
    const auto now=GetTickCount64();
    for(const auto& shot:sniperAssistShots)if(shot.weak&&now>=shot.tick&&now-shot.tick<=30000&&
       Value<void*>(shot.weak,4)==object&&Value<void*>(object,0x7C)==shot.weak&&Value<void*>(object,0x14)==shot.definition&&
       Value<void*>(Player(),0xCC)==shot.ownerWeak&&Value<void*>(shot.ownerWeak,4)==shot.owner)return true;
    return false;
}
// This scope exists only inside the server's real direct-hit calculation.
// Recursive damage to other targets, splash, AI fire and later damage do not
// inherit the assist. The exact target and current native health must match.
__declspec(thread) void* sniperDamageTarget=nullptr;
bool __fastcall SniperDamageDispatchHook(void* projectile,void* target,unsigned a,unsigned b,unsigned c,unsigned d,unsigned e,unsigned f,unsigned g){
    void* previous=sniperDamageTarget;
    sniperDamageTarget=SniperAssistOwned(projectile)&&SniperSoldierObject(target)?target:nullptr;
    __try{return originalSniperDamageDispatch(projectile,target,a,b,c,d,e,f,g);}
    __finally{sniperDamageTarget=previous;}
}
void __fastcall SniperApplyDamageHook(void* target,void* attacker,float damage,unsigned a,unsigned b,unsigned c,unsigned d,unsigned e,unsigned f,unsigned g,unsigned h,unsigned i,unsigned j,unsigned k,unsigned l,unsigned m,unsigned n,unsigned o,unsigned p){
    void* armor=Value<void*>(target,0x3C);const float health=Value<float>(armor,0x10);
    if(sniperAssistProfile&&GetCurrentThreadId()==shellThread&&target&&target==sniperDamageTarget&&SniperOffline()&&Tuning().sniperOneShot&&
       SniperSoldierObject(target)&&Value<void*>(armor,0x0C)==target&&Value<void*>(armor)==game+0x50B570&&
       std::isfinite(damage)&&damage>0&&std::isfinite(health)&&health>0&&health<=100000.f){
        const float boosted=std::max(damage,health+1.f);
        if(boosted>damage)Log("SNIPER183 one-shot assist native damage %.2f -> %.2f",damage,boosted);
        damage=boosted;
    }
    // Prevent nested damage from inheriting this direct hit's permission.
    // Native attribution, invulnerability, death and ragdoll processing all
    // see the same adjusted amount. No health or shared-template writes.
    void* previous=sniperDamageTarget;sniperDamageTarget=nullptr;
    __try{originalSniperApplyDamage(target,attacker,damage,a,b,c,d,e,f,g,h,i,j,k,l,m,n,o,p);}
    __finally{sniperDamageTarget=previous;}
}
bool __fastcall SniperCollisionHook(void* self,void*,void* target,unsigned part,const Vec* velocity,const Vec* offset,unsigned a,unsigned material,unsigned b,unsigned c){
    auto& s=shellFlight;
    const bool followed=sniperImpactProfile&&GetCurrentThreadId()==shellThread&&s.context.infantry&&!s.ending&&
        !shellCancelled.load()&&Tuning().sniperBulletCamera&&ShellSeatLive(s.context)&&s.weak&&
        Value<void*>(s.weak,4)==self&&Value<void*>(self,0x7C)==s.weak&&Value<void*>(self,0x14)==s.definition&&
        Value<void*>(self)==game+0x4F8608&&!Value<BYTE>(self,0x1A1)&&!Value<BYTE>(self,0x21C);
    const bool soldier=followed&&SniperSoldierObject(target);void* weak=s.weak;
    Vec delta{},point{};Mat world{};
    const bool positioned=followed&&Read(offset,0,delta)&&std::isfinite(Length(delta))&&Length(delta)<=100.f&&
        Read(self,0x88,world)&&Rigid(world);
    if(positioned)point=Add(Position(world),delta);
    SniperCollisionScope collision{};collision.projectile=self;
    auto* previous=sniperCollisionScope;sniperCollisionScope=&collision;bool result=false;
    __try{result=originalSniperCollision(self,target,part,velocity,offset,a,material,b,c);}
    __finally{sniperCollisionScope=previous;}
    if(followed&&!collision.continued&&s.weak==weak&&!s.ending){
        BeginSniperImpact(soldier,GetTickCount64());
        s.impactPending=positioned;s.impactPoint=point;
        RefreshSniperSlowMotion();
    }
    return result;
}
bool InstallSniperImpact(){
    const BYTE collision[]={0x55,0x8B,0xEC,0x83,0xEC,0x14};
    const BYTE type[]={0xA1,0x40,0xC2,0x91,0,0xC3};
    const BYTE position[]={0x8B,0x4D,0x14,0xD9,0x01,0xD8,0};
    const BYTE worldPosition[]={0x8D,0x86,0xB8,0,0,0,0x5E,0xC3};
    const BYTE collisionReturn[]={0xC2,0x20,0};
    sniperImpactProfile=shellProfile&&Match(game+0x1F47C0,type,sizeof(type))&&
        Value<void*>(game,0x4F8618)==game+0x1466D0&&Value<void*>(game,0x4F86B8)==game+0x2142A0&&
        Value<void*>(game,0x4F8670)==game+0x31DB10&&Match(game+0x31DB44,worldPosition,sizeof(worldPosition))&&
        Match(game+0x2142BF,collisionReturn,sizeof(collisionReturn))&&
        Match(game+0x2143AF,position,sizeof(position))&&
        Jump(game+0x2142A0,collision,sizeof(collision),(void*)&SniperCollisionHook,(void**)&originalSniperCollision);
    const BYTE dispatch[]={0x55,0x8B,0xEC,0x83,0xEC,0x3C};
    const BYTE damage[]={0x55,0x8B,0xEC,0x81,0xEC,0x64,0x01,0,0};
    const BYTE filtered[]={0xE8,0xC5,0x48,0x10,0,0xD9,0x5D,0x0C};
    const BYTE applyCall[]={0xE8,0xD5,0x50,0x10,0};
    const BYTE damageReturn[]={0xC2,0x44,0};
    const BYTE dispatchReturn[]={0xC2,0x1C,0};
    const BYTE subtract[]={0xD9,0x46,0x10,0x53,0xD8,0x65,0x08};
    sniperAssistProfile=sniperImpactProfile&&Value<void*>(game,0x50B5B0)==game+0x289750&&
        Match(game+0x2898A5,subtract,sizeof(subtract))&&
        Match(game+0xE0C66,filtered,sizeof(filtered))&&
        Match(game+0xE0CC6,applyCall,sizeof(applyCall))&&Match(game+0x1E69F1,damageReturn,sizeof(damageReturn))&&
        Match(game+0x1CB348,dispatchReturn,sizeof(dispatchReturn))&&
        Jump(game+0x1E5DA0,damage,sizeof(damage),(void*)&SniperApplyDamageHook,(void**)&originalSniperApplyDamage)&&
        Jump(game+0x1CB0F0,dispatch,sizeof(dispatch),(void*)&SniperDamageDispatchHook,(void**)&originalSniperDamageDispatch);
    Log("SNIPER183 native collision=%d one-shot profile=%d; assist default off and single-player only",sniperImpactProfile?1:0,sniperAssistProfile?1:0);
    InstallSniperGlass();
    return sniperImpactProfile;
}
