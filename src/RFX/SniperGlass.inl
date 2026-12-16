// Optional SP-only glass penetration. Register the exact weapon/projectile
// pair for every soldier (including AI); shared caliber templates alone do
// not identify sniper shots. Native hit, damage and sound processing remain.
bool sniperGlassProfile=false;
struct SniperGlassShot{void* weak=nullptr;void* definition=nullptr;ULONGLONG tick=0;} sniperGlassShots[128];
void PruneSniperGlassShots(){
    if(GetCurrentThreadId()!=shellThread)return;
    const auto now=GetTickCount64();const bool enabled=sniperGlassProfile&&Tuning().sniperWindowPenetration&&SniperOffline();
    for(auto& p:sniperGlassShots)if(p.weak&&(!enabled||now<p.tick||now-p.tick>30000||
        !Value<void*>(p.weak,4)||Value<void*>(Value<void*>(p.weak,4),0x14)!=p.definition)){
        WreckRelease(p.weak);p={};
    }
}
void RegisterSniperGlassShot(void* component,void* weapon,void* object){
    if(!sniperGlassProfile||GetCurrentThreadId()!=shellThread||!Tuning().sniperWindowPenetration||!SniperOffline()||
       !component||!weapon||!object||Value<void*>(component,0x0C)!=weapon||Value<void*>(object)!=game+0x4F8608||
       !SniperSoldierObject(Value<void*>(weapon,0x28)))return;
    char gun[80]{},round[80]{};
    if(!VehicleTemplateName(Value<void*>(weapon,0x14),gun)||!ShellProjectileName(Value<void*>(object,0x14),round)||
       !SniperProfileMatches(gun,round))return;
    PruneSniperGlassShots();
    for(const auto& p:sniperGlassShots)if(p.weak&&Value<void*>(p.weak,4)==object)return;
    for(auto& p:sniperGlassShots)if(!p.weak){
        void* weak=ShellRetain(object);if(!weak||Value<void*>(weak,4)!=object){WreckRelease(weak);return;}
        p={weak,Value<void*>(object,0x14),GetTickCount64()};return;
    }
}
bool SniperGlassOwned(void* object){
    if(!sniperGlassProfile||GetCurrentThreadId()!=shellThread||!Tuning().sniperWindowPenetration||!SniperOffline()||!object)return false;
    const auto now=GetTickCount64();
    for(const auto& p:sniperGlassShots)if(p.weak&&now>=p.tick&&now-p.tick<=30000&&
       Value<void*>(p.weak,4)==object&&Value<void*>(object,0x7C)==p.weak&&Value<void*>(object,0x14)==p.definition)return true;
    return false;
}
bool SniperGlassVehicle(void* target){
    void* seen[24]{};
    for(unsigned i=0;target&&i<24;++i){
        if(!VehicleObject(target)||SniperSoldierObject(target))return false;
        for(unsigned j=0;j<i;++j)if(seen[j]==target)return false;seen[i]=target;
        if(Value<void*>(target)==game+0x4F2430&&Value<void*>(Value<void*>(target,0x14))==game+0x4F25E0)return true;
        target=Value<void*>(target,0x28);
    }
    return false;
}
bool SniperGlassMaterial(void* material){
    if(Value<void*>(material)!=game+0x4FD820)return false;
    const unsigned n=Value<unsigned>(material,0x18),cap=Value<unsigned>(material,0x1C);
    char name[80]{};if(!n||n>=sizeof(name)||cap<n||cap>4096)return false;
    const char* text=cap<16?static_cast<const char*>(material)+8:Value<const char*>(material,8);
    if(!Copy(name,text,n+1)||name[n])return false;
    for(unsigned i=0;i<n;++i)if(name[i]>='A'&&name[i]<='Z')name[i]+=32;
    const char* names[]={"glass_common","glass_vehicle","glass_bulletproof","penetrable_glass_common",
        "penetrable_glass_vehicle","penetrable_glass_bulletproof","armor_penetrable_glass_vehicle"};
    for(const auto* known:names)if(!strcmp(name,known))return true;
    return false;
}
// The material object is 0x4C bytes (BF2+239F00 constructor). This shallow copy
// lives only through the native penetration call, which reads its properties
// and never retains/frees its name. Redirect ONLY that function's lookup.
struct SniperGlassScope{void* projectile=nullptr;unsigned material=0;alignas(4) BYTE copy[0x4C]{};bool copied=false;};
__declspec(thread) SniperGlassScope* sniperGlassScope=nullptr;
struct SniperCollisionScope{void* projectile=nullptr;bool continued=false;};
__declspec(thread) SniperCollisionScope* sniperCollisionScope=nullptr;
using SniperMaterialLookup=void*(__thiscall*)(void*,unsigned);
SniperMaterialLookup originalSniperMaterialLookup=nullptr;
void* __fastcall SniperMaterialLookupHook(void* self,void*,unsigned id){
    void* native=originalSniperMaterialLookup(self,id);auto* scope=sniperGlassScope;
    if(!scope||_ReturnAddress()!=game+0x219A6D||id!=scope->material||self!=Value<void*>(game,0x5C6C88)||
       !SniperGlassMaterial(native)||!Copy(scope->copy,native,sizeof(scope->copy)))return native;
    // Zero glass-only loss and deflection; one-sided exit advances by the
    // engine's normal 5cm epsilon, never across the vehicle's full thickness.
    const float zero=0;for(unsigned offset:{0x34u,0x38u,0x3Cu,0x40u})memcpy(scope->copy+offset,&zero,4);
    scope->copy[0x44]=1;scope->copy[0x47]=1;scope->copied=true;
    return scope->copy;
}
using SniperPenetrate=bool(__thiscall*)(void*,void*,const Vec*,unsigned,unsigned,float,float,float,float*,Vec*,float*);
SniperPenetrate originalSniperPenetrate=nullptr;
bool __fastcall SniperPenetrateHook(void* self,void*,void* target,const Vec* offset,unsigned part,unsigned material,
    float remaining,float threshold,float dt,float* time,Vec* position,float* damage){
    void* object=self?Value<void*>(static_cast<BYTE*>(self)-4):nullptr;
    SniperGlassScope local{};local.projectile=object;local.material=material;
    auto* previous=sniperGlassScope;
    const bool eligible=Value<void*>(self)==game+0x4F9BDC&&SniperGlassOwned(object)&&SniperGlassVehicle(target);
    sniperGlassScope=eligible?&local:nullptr;
    bool result=false;
    __try{result=originalSniperPenetrate(self,target,offset,part,material,remaining,threshold,dt,time,position,damage);}
    __finally{sniperGlassScope=previous;}
    if(eligible&&local.copied&&result){
        if(sniperCollisionScope&&sniperCollisionScope->projectile==object)sniperCollisionScope->continued=true;
        static unsigned reports=0;if(reports++<12||reports%128==0)Log("SNIPER189 native glass penetration material=%u; original material, audio and subsequent hits retained",material);
    }
    return result;
}
bool InstallSniperGlass(){
    const BYTE penetrate[]={0x55,0x8B,0xEC,0x81,0xEC,0xA0,0,0,0};
    const BYTE lookup[]={0x55,0x8B,0xEC,0x51,0x56,0x8B,0xF1};
    const BYTE call[]={0x52,0xFF,0x50,0x28};
    const BYTE tail[]={0xC2,0x28,0};
    const BYTE oneSided[]={0x8B,0x03,0x8B,0xCB,0xFF,0x50,0x40};
    const BYTE loss[]={0xD9,0x41,0x34,0xC3},minimum[]={0xD9,0x41,0x38,0xC3},maximum[]={0xD9,0x41,0x3C,0xC3},deviation[]={0xD9,0x41,0x40,0xC3};
    sniperGlassProfile=sniperImpactProfile&&Value<void*>(game,0x4F9BFC)==game+0x219A50&&
        Value<void*>(game,0x4FDAF8)==game+0x23B6B0&&
        Match(game+0x219A69,call,sizeof(call))&&Match(game+0x21A07A,tail,sizeof(tail))&&
        Match(game+0x219DD1,oneSided,sizeof(oneSided))&&
        Value<void*>(game,0x4FD858)==game+0x239A90&&Match(game+0x239A90,loss,sizeof(loss))&&
        Value<void*>(game,0x4FD860)==game+0x239AB0&&Match(game+0x239AB0,minimum,sizeof(minimum))&&
        Value<void*>(game,0x4FD868)==game+0x2407C0&&Match(game+0x2407C0,maximum,sizeof(maximum))&&
        Value<void*>(game,0x4FD870)==game+0x2407D0&&Match(game+0x2407D0,deviation,sizeof(deviation))&&
        Jump(game+0x23B6B0,lookup,sizeof(lookup),(void*)&SniperMaterialLookupHook,(void**)&originalSniperMaterialLookup)&&
        Jump(game+0x219A50,penetrate,sizeof(penetrate),(void*)&SniperPenetrateHook,(void**)&originalSniperPenetrate);
    Log("SNIPER189 vehicle glass profile=%d; default off, all sniper owners, Single Player only",sniperGlassProfile?1:0);
    return sniperGlassProfile;
}
