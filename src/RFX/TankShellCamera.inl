// r179: opt-in audiovisual camera. Native projectile, aiming and damage
// ownership remain in BF2. Optional local sniper damage assist is separately
// guarded in SniperImpact.inl. Weak-handle operations run on the game thread.
struct ShellContext {
    void* player=nullptr;void* owner=nullptr;void* ownerWeak=nullptr;void* seat=nullptr;
    void* root=nullptr;void* seatDefinition=nullptr;void* rootDefinition=nullptr;void* weapon=nullptr;
    Mat head{};std::uint64_t origin=0,generation=0;ULONGLONG tick=0;DWORD thread=0;
    bool eligible=false,cancelDown=false,infantry=false;char rootName[80]{};
} shellContext;
struct ShellFlight {
    void* weak=nullptr;void* definition=nullptr;ShellContext context{};
    Mat rail{},camera{},tracking{};Vec launch{},last{},direction{},launchVelocity{},display{};
    SniperMotion::Track motion{};SniperMotion::Contact contact{};bool motionReported=false;
    ULONGLONG born=0,viewStart=0,sampleTick=0,movingTick=0,endTick=0;
    float launchSpeed=0;unsigned samples=0;
    bool impactSoldier=false,impactPending=false,cinematic=false;Vec impactPoint{};
    bool viewed=false,ending=false,cancelArmed=false,backArmed=false,delayed=false,proximityChecked=false,visualReported=false,marker=false;
} shellFlight;
bool shellProfile=false;DWORD shellThread=0;ULONGLONG shellCooldown=0;
std::atomic<ULONGLONG> shellPublished{0};std::atomic<bool> shellCancelled{false};
bool ShellPublished(){const auto t=shellPublished.load();const auto n=GetTickCount64();return t&&n>=t&&n-t<=150&&!shellCancelled.load();}
#include "SniperCamera.inl"
#include "TankShellAudio.inl"
bool ShellSeatLive(const ShellContext& c){
    return c.eligible&&c.player==Player()&&!Value<BYTE>(c.player,0xE8)&&
        Value<void*>(c.player,0xCC)==c.ownerWeak&&Value<void*>(c.ownerWeak,4)==c.owner&&
        Value<void*>(Value<void*>(c.player,0x80),4)==c.seat&&
        Value<void*>(c.seat,0x14)==c.seatDefinition&&Value<void*>(c.root,0x14)==c.rootDefinition&&VehicleObject(c.root)&&
        (!c.infantry||(c.seat==c.owner&&c.weapon&&Value<void*>(c.weapon,0x28)==c.owner&&InventoryItem(c.owner,Value<int>(c.owner,0x1E0))==c.weapon));
}
bool ShellWeaponOwned(const ShellContext& c,void* weapon){
    if(c.infantry)return c.weapon==weapon&&ShellSeatLive(c);
    void* node=weapon;
    for(unsigned depth=0;node&&depth<24;++depth){
        if(node==c.seat)return true;
        // A different PCO, including a roof gun on our own tank, is not us.
        if(node==c.owner||Value<void*>(node)==game+0x4F2430)return false;
        void* parent=Value<void*>(node,0x28);if(parent==node)return false;node=parent;
    }return false;
}
bool ShellProfileMatches(const char* root,const char* weapon,const char* projectile){
    struct Entry{const char* root;const char* weapon;const char* projectile;};
    static const Entry entries[]={
#include "TankShellProfiles.inl"
    };
    for(const auto& e:entries)if(!strcmp(root,e.root)&&!strcmp(weapon,e.weapon)&&!strcmp(projectile,e.projectile))return true;
    return false;
}
#include "TankShellVisual.inl"
bool ShellOwnTracer(void* object,void* projectile){
    return object&&static_cast<BYTE*>(object)+0x154==ShellTracer(projectile);
}
bool ShellNearObstacle(const ShellFlight& s,void* projectile){
    Vec start=Add(s.launch,Scale(s.direction,.15f));const Vec end=Add(s.launch,Scale(s.direction,30.f));
    void* ignore=s.context.root;
    for(unsigned attempt=0;attempt<4;++attempt){
        Vec hit{};void* object=nullptr;
        if(!WorldSegmentObject(start,end,ignore,hit,object))return false;
        bool own=object==projectile||ShellOwnTracer(object,projectile);
        void* p=object;
        for(unsigned depth=0;!own&&p&&depth<24;++depth){
            if(p==s.context.root){own=true;break;}
            // Only walk a bounded number of parents; malformed data must not
            // stall rendering. The native hierarchy is normally very short.
            void* next=Value<void*>(p,0x28);if(next==p)break;p=next;
        }
        if(!own)return true;
        start=Add(hit,Scale(s.direction,.25f));ignore=object;
        if(Dot(Sub(end,start),s.direction)<=0)return false;
    }
    return true;
}
bool ShellCameraHit(Vec start,Vec end,void* projectile,Vec& hit){
    void* ignore=projectile;const Vec direction=Unit(Sub(end,start));
    for(unsigned attempt=0;attempt<4;++attempt){
        void* object=nullptr;
        if(!WorldSegmentObject(start,end,ignore,hit,object))return false;
        if(object!=projectile&&!ShellOwnTracer(object,projectile))return true;
        start=Add(hit,Scale(direction,.03f));ignore=object;
        if(Dot(Sub(end,start),direction)<=0)return false;
    }
    return true;
}
void* ShellRetain(void* object){
    __try{
        if(!shellProfile||!VehicleObject(object))return nullptr;
        void* weak=nullptr;reinterpret_cast<void*(__thiscall*)(void*,void**)>(game+0x320890)(object,&weak);return weak;
    }__except(EXCEPTION_EXECUTE_HANDLER){return nullptr;}
}
#include "SniperSlowMotion.inl"
#include "SniperFlightMotion.inl"
#include "SniperImpact.inl"
void ResetShellFlight(const char* reason){
    StopSniperSlowMotion();
    // Render/update callbacks are serialized. Never release a native weak
    // handle on the OpenXR loading keeper or an unrelated projectile worker.
    if(shellThread&&GetCurrentThreadId()!=shellThread){shellCancelled.store(true);return;}
    if(shellFlight.weak){
        WreckRelease(shellFlight.weak);shellCooldown=GetTickCount64()+350;
        Log("SHELL179 return reason=%s samples=%u preset=%s",reason,shellFlight.samples,shellFlight.context.infantry?"sniper immediate":shellFlight.delayed?"long shots":"launch");
    }
    shellFlight={};shellVisual={};shellPairActive=false;shellPublished.store(0);ShellWind::Stop();ClearSniperCinematicPose();
}
void ShellShotCreated(void* component,void* weapon,void* projectile,const Vec* velocity){
    RegisterSniperAssistShot(component,weapon,projectile);
    RegisterSniperGlassShot(component,weapon,projectile);
    if(!shellProfile||GetCurrentThreadId()!=shellThread||!component||!weapon||!projectile||shellFlight.weak)return;
    const auto now=GetTickCount64();const auto& c=shellContext;
    if(!(c.infantry?Tuning().sniperBulletCamera:Tuning().tankShellCamera)||!c.eligible||now<c.tick||now-c.tick>150||now<shellCooldown||
       shellCancelled.load()||c.generation!=referenceGeneration||!ShellSeatLive(c)||!ShellWeaponOwned(c,weapon))return;
    char gun[80]{},shot[80]{};
    if(!VehicleTemplateName(Value<void*>(weapon,0x14),gun)||!ShellProjectileName(Value<void*>(projectile,0x14),shot)||
       !(c.infantry?SniperProfileMatches(gun,shot):ShellProfileMatches(c.rootName,gun,shot)))return;
    Vec speed{};if(!Read(velocity,0,speed)||!std::isfinite(Length(speed))||Length(speed)>2500.f||(c.infantry&&Length(speed)<1.f))return;
    Mat launch{},hull{};
    if(!Read(projectile,0x88,launch)||!Rigid(launch)||!Read(c.root,0x88,hull)||!Rigid(hull)||
       Length(Sub(Position(launch),Position(hull)))>25.f)return;
    void* weak=ShellRetain(projectile);if(!weak||Value<void*>(weak,4)!=projectile){WreckRelease(weak);return;}
    shellFlight={};auto& s=shellFlight;s.weak=weak;s.definition=Value<void*>(projectile,0x14);s.context=c;
    s.rail=ShellCamera::Rail(launch);s.launch=s.last=Position(launch);s.tracking=c.head;s.direction=Unit(Row(launch,2));
    if(c.infantry){s.direction=Unit(speed);s.rail=ShellCamera::Rail(Facing(launch,s.direction));SniperProfileMatches(gun,shot,&s.marker);}
    s.delayed=!c.infantry&&Tuning().tankShellStyle>=.5f;
    s.cinematic=c.infantry&&Tuning().sniperCameraStyle>=.5f;
    if(s.cinematic&&!CaptureSniperCinematicPose(weapon)){
        s.cinematic=false;Log("SNIPER189 firing pose unavailable; existing bullet follow retained");
    }
    s.launchSpeed=Length(speed);s.launchVelocity=speed;
    s.born=s.sampleTick=s.movingTick=now;s.cancelArmed=!c.cancelDown;s.backArmed=!(GetAsyncKeyState(VK_BACK)&0x8000);
    RefreshSniperSlowMotion();
    shellPublished.store(0);Log("SHELL179 candidate root=%s weapon=%s projectile=%s; preset=%s speed=%.2f",c.rootName,gun,shot,c.infantry?"sniper immediate":s.delayed?"long shots":"launch",s.launchSpeed);
}
void UpdateShellView(const Runtime::Frame& frame){
    shellPairActive=false;shellVisual={};const auto now=GetTickCount64();
    if(!shellThread)shellThread=GetCurrentThreadId();if(GetCurrentThreadId()!=shellThread)return;
    PruneSniperAssistShots();
    PruneSniperGlassShots();
    const bool cancelled=shellCancelled.exchange(false);
    const bool allowed=shellProfile&&(Tuning().tankShellCamera||Tuning().sniperBulletCamera)&&frame.valid&&frame.focused&&frame.shouldRender&&
        referenceValid&&!helmet.active&&!FlatMenuActive()&&LocalAlive();
    if(cancelled||!allowed){shellContext={};ResetShellFlight(cancelled?"cancel/menu/focus":"not eligible");return;}
    ShellContext c{};
    if(Tuning().sniperBulletCamera&&SniperContext(c)){}
    else if(Tuning().tankShellCamera&&vehicleViewValid){
        c={};c.player=Player();c.owner=vehicleSample.owner;c.ownerWeak=vehicleSample.weak;c.seat=vehicleSample.seat;
        c.seatDefinition=vehicleSample.definition;c.root=vehicleSample.root;c.rootDefinition=Value<void*>(c.root,0x14);
        c.eligible=!vehicleSample.aircraft&&!vehicleSample.personalWeapon&&AimedSeat(vehicleSample.role)&&VehicleName(c.rootDefinition,c.rootName);
    }else c={};
    c.head=frame.head;c.origin=frame.origin;c.generation=referenceGeneration;c.tick=now;c.thread=shellThread;
    c.cancelDown=frame.hands[1].secondary;
    shellContext=c;auto& s=shellFlight;
    if(!s.weak){shellPublished.store(0);ShellWind::Update(0);return;}
    if(!c.eligible||c.infantry!=s.context.infantry||!ShellSeatLive(s.context)||s.context.seat!=c.seat||s.context.root!=c.root||
       frame.origin!=s.context.origin||referenceGeneration!=s.context.generation||s.delayed!=(!c.infantry&&Tuning().tankShellStyle>=.5f)||now<s.born||now-s.born>(s.context.infantry?30000:ShellCamera::MaximumMs)){
        ResetShellFlight("seat/tracking/timeout");return;
    }
    const bool back=(GetAsyncKeyState(VK_BACK)&0x8000)!=0;
    if(!frame.hands[1].secondary)s.cancelArmed=true;if(!back)s.backArmed=true;
    if((s.cancelArmed&&frame.hands[1].secondary)||(s.backArmed&&back)){ResetShellFlight("B/backspace");return;}
    // Retain r187 early-impact correction for sniper shots only.
    if(s.context.infantry&&s.ending&&!s.viewed){ResetShellFlight("impact before view");return;}
    void* object=Value<void*>(s.weak,4);Mat world{};
    const bool valid=object&&Value<void*>(object,0x7C)==s.weak&&Value<void*>(object,0x14)==s.definition&&
        VehicleObject(object)&&Read(object,0x88,world)&&Rigid(world);
    if(!valid){
        // A shell destroyed before any rendered sample must not cause a
        // muzzle flashback. Native deletion is the end, not a fabricated hit.
        if(!s.viewed){ResetShellFlight("ended before view");return;}
        if(!s.ending){
            if(s.context.infantry)BeginSniperImpact(false,now);
            else{s.ending=true;s.endTick=now;StopSniperSlowMotion();ShellWind::Stop();}
        }
    }else if(!s.ending){
        const Vec p=Position(world);
        if(!ShellCamera::SampleValid(p,s.last,now,s.sampleTick,s.launchSpeed)){
            Log("SHELL179 rejected sample dt=%llu distance=%.3f speed=%.2f first=%d",now>=s.sampleTick?now-s.sampleTick:0,Length(Sub(p,s.last)),s.launchSpeed,s.samples==0);
            ResetShellFlight("invalid/stale sample");return;
        }
        if(!s.samples)Log("SHELL179 first sample dt=%llu distance=%.3f",now-s.sampleTick,Length(Sub(p,s.last)));
        ++s.samples;
        if(Length(Sub(p,s.last))>.001f)s.movingTick=now;
        if(now-s.movingTick>(SniperSlowRequested()?1500:ShellCamera::StaleMs)){ResetShellFlight("stationary projectile");return;}
        s.last=p;s.sampleTick=now;
        if(!s.proximityChecked){
            s.proximityChecked=true;
            // Check the actual launch direction, not HMD aim. Never alter the
            // shot. A close obstacle suppresses either presentation preset.
            if(!s.context.infantry&&ShellNearObstacle(s,object)){
                ResetShellFlight("nearby target/obstruction");return;
            }
        }
        if(!s.viewed&&s.delayed&&now-s.born<1000){shellPublished.store(0);ShellWind::Update(0);return;}
        if(!s.viewed){s.viewed=true;s.viewStart=now;s.tracking=frame.head;}
        // Delayed mode joins the current airborne shell without replaying its
        // travel from the muzzle or pulling the player through that distance.
        // The visible tracer has its own native interpolated mesh transform.
        // Snapshot it once per stereo pair and present the same pose in both
        // eyes. Never move its simulation object or change its shared template.
        const Vec nativeVisual=CaptureShellVisual(object,p,s.launchSpeed);
        const Vec visual=s.context.infantry?SmoothSniperFlight(object,p,nativeVisual):nativeVisual;
        s.display=visual;
        s.camera=s.context.infantry?SniperFollowPose(s.rail,visual):ShellCamera::Pose(s.rail,s.delayed?visual:s.launch,visual,s.delayed?.18f:float(now-s.viewStart)*.001f);
        if(s.cinematic)s.camera=SniperIntro::Pose(s.rail,s.launch,s.camera,float(now-s.viewStart)*.001f);
        if(s.context.infantry)s.camera=SniperAir::Camera(s.camera,float(now-s.viewStart)*.001f,s.cinematic);
        // The offset stays level unless actual geometry requires clearance.
        Vec camera=Position(s.camera),hit{};float ground=0;
        const Vec anchor=(s.context.infantry||s.delayed)?visual:Add(s.launch,Scale(Sub(visual,s.launch),ShellCamera::Ease(float(now-s.viewStart)*.01f)));
        if(ShellCameraHit(anchor,camera,object,hit)){
            const float d=Length(Sub(hit,anchor));if(d<.12f){ResetShellFlight("camera obstruction");return;}
            camera=Add(hit,Scale(Unit(Sub(anchor,camera)),.10f));
        }
        if(TerrainHeight(camera,ground)&&camera.y<ground+.12f)camera.y=ground+.12f;
        SetPosition(s.camera,camera);
    }
    if(s.ending&&s.context.infantry&&s.impactPending){
        // The native collision supplies the actual contact, before delayed
        // projectile cleanup. Free look and the original sound mix remain.
        s.impactPending=false;s.camera=SniperFollowPose(s.rail,s.impactPoint);
        Vec camera=Position(s.camera),hit{};float ground=0;
        if(ShellCameraHit(s.impactPoint,camera,object,hit)){
            if(Length(Sub(hit,s.impactPoint))<.12f){ResetShellFlight("impact camera obstruction");return;}
            camera=Add(hit,Scale(Unit(Sub(s.impactPoint,camera)),.10f));
        }
        if(TerrainHeight(camera,ground)&&camera.y<ground+.12f)camera.y=ground+.12f;
        SetPosition(s.camera,camera);
    }
    // Scenery gets only a few normal-speed frames for native impact audio.
    const ULONGLONG endHold=s.context.infantry?(s.impactSoldier?500:80):ShellCamera::EndHoldMs;
    if(s.ending&&(now<s.endTick||now-s.endTick>=endHold)){ResetShellFlight("end of flight");return;}
    if(!Rigid(s.camera)){ResetShellFlight("invalid camera");return;}
    RefreshSniperSlowMotion();
    shellPairActive=true;PublishShellSound(frame,now);shellPublished.store(now);
    // Keep native impact audio at the stationary end-of-flight camera, but
    // flush wind immediately. Never synthesize an explosion from deletion.
    if(!s.ending)ShellWind::Update(.15f+.30f*ShellCamera::Ease(float(now-s.viewStart)/400.f));
}
bool InstallShellCamera(){
    const BYTE weak[]={0x55,0x8B,0xEC,0x56,0x8B,0xF1,0x83,0x7E,0x7C,0};
    const BYTE release[]={0x55,0x8B,0xEC,0x5D,0xFF,0x25};
    shellProfile=vehicleProfile&&physicalThrowProfile&&inventoryWorldProfile&&Match(game+0x320890,weak,sizeof(weak))&&Match(game+0x2D10,release,sizeof(release));
    InstallShellVisual();
    InstallShellSound();
    InstallSniperClock();
    InstallSniperMotion();
    InstallSniperImpact();
    Log("SHELL179 profile=%d tracer=%d default off; both tank presets and immediate sniper toggle for BF2/XPack/DZB2",shellProfile?1:0,shellVisualProfile?1:0);return shellProfile;
}
