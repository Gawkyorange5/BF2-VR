// Optional presentation only. Observe the native SoldierBasedRecoilComp's
// signed random draw AFTER the original routine, only from its fire notifier.
// Never draw another random value or call a native recoil setter/getter.
SRWLOCK visualRecoilLock=SRWLOCK_INIT;
WeaponRecoil::Events visualRecoilEvents{};
struct VisualRecoilIdentity {
    void* owner=nullptr;void* weapon=nullptr;void* weak=nullptr;void* rig=nullptr;void* seat=nullptr;
    std::uint64_t origin=0,generation=0;
};
VisualRecoilIdentity visualRecoilIdentity{};
WeaponRecoil::Kick visualRecoilSample{};std::uint64_t visualRecoilFrame=0;
bool visualRecoilSampleValid=false,visualRecoilProfile=false;
unsigned visualRecoilKicks=0;
bool SameVisualRecoil(const VisualRecoilIdentity& a,const VisualRecoilIdentity& b){
    return a.owner==b.owner&&a.weapon==b.weapon&&a.weak==b.weak&&a.rig==b.rig&&a.seat==b.seat&&a.origin==b.origin&&a.generation==b.generation;
}
void ResetVisualRecoilLocked(){visualRecoilEvents={};visualRecoilSample={};visualRecoilFrame=0;visualRecoilSampleValid=false;}
void ClearVisualRecoil(){
    AcquireSRWLockExclusive(&visualRecoilLock);ResetVisualRecoilLocked();visualRecoilIdentity={};ReleaseSRWLockExclusive(&visualRecoilLock);
}
bool VisualRecoilReloadAllowed(void* owner,void* weapon){
    AcquireSRWLockShared(&reloadLock);
    const bool interaction=reload.owner==owner&&reload.weapon==weapon&&reload.phase!=ReloadPhase::Idle&&
        reload.phase!=ReloadPhase::Finish&&reload.phase!=ReloadPhase::HandleReady;
    ReleaseSRWLockShared(&reloadLock);return !interaction;
}
bool VisualRecoilContext(const Runtime::Frame& f,VisualRecoilIdentity& id){
    if(!visualRecoilProfile||!Tuning().visualWeaponRecoil||!Config().hands||!referenceValid||!f.valid||!f.focused||
       !f.hands[1].gripValid||!f.hands[1].aimValid||MenuActive()||!LocalAlive())return false;
    DWORD process=0;GetWindowThreadProcessId(GetForegroundWindow(),&process);if(process!=GetCurrentProcessId())return false;
    id.owner=Soldier();id.weak=Value<void*>(Player(),0xCC);id.rig=Value<void*>(id.owner,0x288);
    id.seat=Value<void*>(Value<void*>(Player(),0x80),4);id.origin=f.origin;id.generation=referenceGeneration;
    if(!id.owner||Value<void*>(id.weak,4)!=id.owner||Value<int>(id.owner,0x2B8)!=0||Value<void*>(id.owner,0x254)||
       (id.seat&&id.seat!=id.owner&&!PassengerWeaponSeat(id.owner))||InventoryStowed(id.owner))return false;
    id.weapon=InventoryItem(id.owner,Value<int>(id.owner,0x1E0));
    return id.weapon&&Value<void*>(id.weapon,0x28)==id.owner;
}
bool VisualRecoilOwned(const VisualRecoilIdentity& id,void* weapon){
    // Attached launchers can emit the shot while their rifle stays selected.
    for(unsigned depth=0;weapon&&weapon!=id.owner&&depth<8;++depth){
        if(weapon==id.weapon)return true;void* parent=Value<void*>(weapon,0x28);if(parent==weapon)break;weapon=parent;
    }
    return false;
}
bool VisualNativeComponent(void* base,void*& weapon){
    if(!base||Value<void*>(base)!=game+0x4F61E4||Value<void*>(base,0x10)!=game+0x4F6138)return false;
    void* definition=Value<void*>(base,0x98);
    if(Value<void*>(definition)!=game+0x4F6388||Value<BYTE>(definition,0x34)!=1)return false;
    weapon=Value<void*>(base,0x0C);
    return weapon&&Value<void*>(weapon,0x198)==static_cast<BYTE*>(base)+0x10;
}
float VisualRecoilStepSeconds();
bool VisualRecoilCurve(void* base,WeaponRecoil::Curve& out){
    void* definition=Value<void*>(base,0x98);
    // ABI checked at installation. Copy only a bounded, valid native vector.
    // No native calls, new random draw, heap allocation or template write.
    const unsigned offset=Value<BYTE>(definition,0x35)?0x58:0x48;
    const auto begin=Value<std::uintptr_t>(definition,offset+4);
    const auto end=Value<std::uintptr_t>(definition,offset+8);
    const auto limit=Value<std::uintptr_t>(definition,offset+12);
    if(begin==end&&end<=limit){const float zero=0;return out.Read(&zero,1,VisualRecoilStepSeconds());}
    if(!begin||(begin&3)||end<begin||end>limit||(end-begin)%4||
       end-begin<4||end-begin>WeaponRecoil::Curve::Capacity*sizeof(float))return false;
    float values[WeaponRecoil::Curve::Capacity]{};
    if(!Copy(values,reinterpret_cast<void*>(begin),end-begin))return false;
    return out.Read(values,unsigned((end-begin)/sizeof(float)),VisualRecoilStepSeconds());
}
void ObserveVisualRecoil(void* weapon,bool confirmed,float pitch=0,float yaw=0,const WeaponRecoil::Curve& curve={}){
    if(weapon!=handWeapon&&Value<void*>(weapon,0x28)!=handWeapon)return;
    Runtime::Frame f{};VisualRecoilIdentity id{};
    if(!Runtime::Snapshot(f)||!VisualRecoilContext(f,id)){ClearVisualRecoil();return;}
    if(!VisualRecoilOwned(id,weapon))return;
    const auto now=GetTickCount64();if(now<f.tick||now-f.tick>150)return;
    const unsigned frame=Value<unsigned>(game+0x5A7428);
    AcquireSRWLockExclusive(&visualRecoilLock);
    if(!SameVisualRecoil(id,visualRecoilIdentity)){ResetVisualRecoilLocked();visualRecoilIdentity=id;}
    const unsigned before=visualRecoilEvents.motion.cursor;
    if(confirmed)visualRecoilEvents.Confirm(reinterpret_cast<std::uintptr_t>(weapon),frame,now);
    else visualRecoilEvents.Native(reinterpret_cast<std::uintptr_t>(weapon),frame,now,pitch,yaw,curve);
    const bool emitted=visualRecoilEvents.motion.cursor!=before;
    WeaponRecoil::Motion::Event last{};
    if(emitted){last=visualRecoilEvents.motion.events[(visualRecoilEvents.motion.cursor-1)%WeaponRecoil::Motion::Capacity];++visualRecoilKicks;}
    const unsigned count=visualRecoilKicks;
    ReleaseSRWLockExclusive(&visualRecoilLock);
    if(emitted&&(count<=8||count%500==0))Log("RECOIL185 native kick=%u weapon=%p pitch=%.4f yaw=%.4f tick=%u curve=%u stepMs=%.3f nativePeak=%.4f",count,weapon,last.pitch,last.yaw,frame,last.curve.count,last.curve.stepMs,last.curve.peak);
}
void VisualRecoilShotCreated(void* component,void* weapon,void* projectile){
    if(!projectile||!component||!weapon||!visualRecoilProfile||!Tuning().visualWeaponRecoil)return;
    if(weapon!=handWeapon&&Value<void*>(weapon,0x28)!=handWeapon)return;
    void* recoil=Value<void*>(weapon,0x198);void* nativeWeapon=nullptr;
    if(!recoil||!VisualNativeComponent(static_cast<BYTE*>(recoil)-0x10,nativeWeapon)||nativeWeapon!=weapon)return;
    ObserveVisualRecoil(weapon,true);
}
using NativeRecoilRandom=void(__thiscall*)(void*);
NativeRecoilRandom originalVisualRecoil=nullptr;
void __fastcall VisualRecoilNativeHook(void* base,void*){
    const void* caller=_ReturnAddress();
    originalVisualRecoil(base);
    // +209153 re-evaluates predicted history; never treat it as another shot.
    if(caller!=game+0x2092FB||!Tuning().visualWeaponRecoil)return;
    void* weapon=nullptr;if(!VisualNativeComponent(base,weapon))return;
    if(weapon!=handWeapon&&Value<void*>(weapon,0x28)!=handWeapon)return;
    float pitch=0,yaw=0;if(!Read(base,0x90,pitch)||!Read(base,0x94,yaw))return;
    WeaponRecoil::Curve curve{};VisualRecoilCurve(base,curve);
    ObserveVisualRecoil(weapon,false,pitch,yaw,curve);
}
WeaponRecoil::Kick SampleVisualRecoil(const Runtime::Frame& f,bool allowed){
    VisualRecoilIdentity id{};
    if(!allowed||!VisualRecoilContext(f,id)){ClearVisualRecoil();return {};}
    AcquireSRWLockExclusive(&visualRecoilLock);
    if(!SameVisualRecoil(id,visualRecoilIdentity)){ResetVisualRecoilLocked();visualRecoilIdentity=id;}
    if(!visualRecoilSampleValid||visualRecoilFrame!=f.id){
        visualRecoilSample=visualRecoilEvents.motion.Sample(f.tick);visualRecoilFrame=f.id;visualRecoilSampleValid=true;
    }
    const auto result=visualRecoilSample;ReleaseSRWLockExclusive(&visualRecoilLock);return result;
}
void InstallVisualRecoil(){
    const BYTE signature[]={0x55,0x8B,0xEC,0x83,0xEC,0x08};
    const BYTE frame[]={0xA1,0x28,0x74,0x9A,0,0xC3};
    const BYTE pitch[]={0xD9,0x9F,0x90,0,0,0};const BYTE yaw[]={0xD9,0x9F,0x94,0,0,0};
    const BYTE graph[]={0x8B,0x81,0x88,0,0,0,0x80,0x78,0x35,0,0x74,4,0x83,0xC0,0x58,0xC3,0x83,0xC0,0x48,0xC3};
    visualRecoilProfile=Match(game+0xC4420,frame,sizeof(frame))&&Match(game+0x20906A,pitch,sizeof(pitch))&&
        Match(game+0x20908F,yaw,sizeof(yaw))&&Value<void*>(game+0x4F61D4)==game+0x208CE0&&
        Value<void*>(game+0x4F61D0)==game+0x208CF0&&Value<void*>(game+0x4F6170)==game+0x2092B0&&
        Value<void*>(game+0x4F61E0)==game+0x208CB0&&Match(game+0x208CB0,graph,sizeof(graph))&&
        Jump(game+0x209000,signature,sizeof(signature),reinterpret_cast<void*>(&VisualRecoilNativeHook),reinterpret_cast<void**>(&originalVisualRecoil));
    Log("RECOIL185 native graph observer=%d; 2x visual force, authored rise/return, bounded curve gain; no shot or HMD changes",visualRecoilProfile?1:0);
}
