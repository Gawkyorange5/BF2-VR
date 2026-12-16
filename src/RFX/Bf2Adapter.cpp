#include "Bf2Adapter.h"
#include "ToySoldiers.h"
#include "LiveVehicleScale.h"
#include "SlotManipulation.h"
#include "RoomTurn.h"
#include "ScopeAdsPolicy.h"
#include "IronSightAim.h"
#include "NativeReflexHud.h"
#include "NativeOpticProfiles.h"
#include "NativeOpticMod.inl"
#include "ModelDetail.h"
#include "ViewDistance.h"
#include "AtmosphereLibrary.h"
#include "WeaponOpticHousing.h"
#include <d3dx9tex.h>
#include "VrSettingsMenu.h"
#include "CombatFeedback.h"
#include "FiringCameraShake.h"
#include "ShellCameraMath.h"
#include "SniperIntro.h"
#include "SniperAir.h"
#include "SniperMuzzle.h"
#include "SniperFlightMotion.h"
#include "SniperScopeZoom.h"
#include "LiveSettings.h"
#include "ShellWind.h"
#include "DrivingControls.h"
#include <MinHook.h>
#include "CleanVR.h"
#include "VrSettings.h"
#include "Refractor.h"
#include "ReloadAudio.h"
#include "FrameTiming.h"
#include "InventoryGameplay.h"
#include <cstring>
#include <cmath>
#include <cstdint>
#include <intrin.h>
#include "VisualRecoil.h"
#include <atomic>
#include <map>
#include <unordered_map>
#include <algorithm>
#include <iterator>

namespace CleanVR { namespace Engine { namespace {
float LocalToySize(){
    const float preset=Tuning().toySoldierPreset;
    return preset==4?ToyProfileScale("local_soldier"):ToySoldiers::Factor(preset);
}
BYTE* game=nullptr;BYTE* render=nullptr;bool installed=false,attempted=false;
template<class T> bool Read(const void* base,size_t offset,T& out){__try{if(!base)return false;memcpy(&out,static_cast<const BYTE*>(base)+offset,sizeof(T));return true;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
bool Copy(void* dest,const void* src,size_t length){__try{if(!dest||!src)return false;memcpy(dest,src,length);return true;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
template<class T>T Value(const void* p,size_t o=0){T result{};Read(p,o,result);return result;}
bool Match(const BYTE* p,const BYTE* signature,size_t length){__try{return p&&memcmp(p,signature,length)==0;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
bool Code(const void* p,HMODULE mod){
    MEMORY_BASIC_INFORMATION mbi{};return p&&VirtualQuery(p,&mbi,sizeof(mbi))&&mbi.AllocationBase==mod&&(mbi.Protect&(PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE));
}
bool Jump(BYTE* target,const BYTE* expected,size_t length,void* hook,void** original){
    if(length<5||length>16||!Match(target,expected,length)){Log("PROFILE mismatch at %p; hook omitted",target);return false;}
    BYTE* trampoline=static_cast<BYTE*>(VirtualAlloc(nullptr,length+5,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));if(!trampoline)return false;
    memcpy(trampoline,target,length);trampoline[length]=0xE9;*reinterpret_cast<LONG*>(trampoline+length+1)=(LONG)(target+length-(trampoline+length+5));
    DWORD old=0;if(!VirtualProtect(target,length,PAGE_EXECUTE_READWRITE,&old)){VirtualFree(trampoline,0,MEM_RELEASE);return false;}
    // Publish the trampoline before enabling the entry point.
    *original=trampoline;target[0]=0xE9;*reinterpret_cast<LONG*>(target+1)=(LONG)(static_cast<BYTE*>(hook)-(target+5));for(size_t i=5;i<length;++i)target[i]=0x90;
    DWORD ignored;VirtualProtect(target,length,old,&ignored);FlushInstructionCache(GetCurrentProcess(),target,length);FlushInstructionCache(GetCurrentProcess(),trampoline,length+5);return true;
}
void* ClassRaw(const char* name){if(!DICE::detail::g_pClassManager)return nullptr;DICE::std::string key(name);return DICE::detail::g_pClassManager->getClassByName(&key);}
void* Class(const char* name){__try{return ClassRaw(name);}__except(EXCEPTION_EXECUTE_HANDLER){return nullptr;}}
void* Player(){return Value<void*>(Class("PlayerManager"),0x60);}
void* Soldier(){return Value<void*>(Value<void*>(Player(),0xCC),4);}
Mat reference=Identity();bool referenceValid=false;
std::uint64_t referenceGeneration=0;
bool InventoryStowed(void* owner);
bool InventoryFirePolicy(void* owner,float& primary,float& secondary);
std::atomic<void*> roadInputOwner{nullptr};
std::atomic<void*> roadInputSeat{nullptr};
std::atomic<void*> roadActiveOwner{nullptr};
std::atomic<void*> roadActiveSeat{nullptr};
std::atomic<void*> roadFiringSeat{nullptr};
std::atomic<ULONGLONG> roadInputTick{0};
// Retail control-map IDs c_PIFire and c_PIAltFire.
constexpr unsigned roadPrimaryFire=8,roadAltFire=31;
#include "InfantryLocomotion.inl"
#include "LadderLook.inl"
// VehicleView/closed-loop aim adapted from BF2142VR (MIT), with independently
// inspected BF2 layouts. Only the local player's occupied PCO is considered.
bool vehicleProfile=false,vehicleViewValid=false,vehicleHeadAim=true;
struct VehicleSample {
    void* owner=nullptr;void* weak=nullptr;void* seat=nullptr;void* root=nullptr;void* definition=nullptr;
    VehicleRole role=VehicleRole::Infantry;bool aircraft=false,rolePending=false,freeLook=false,personalWeapon=false,roadWeapon=false;
    float toySize=1.f,rootScale=1.f,bakedSize=1.f,drawRatio=1.f;int toyGroup=-1;
    ULONGLONG roleAttempt=0;const char* roleEvidence=nullptr;Mat world{};char name[80]{};
    void* remoteCamera=nullptr;Mat remoteWorld{};
};
VehicleSample vehicleSample{};
Mat vehicleLocal{},vehicleBase{},vehicleNative{};float vehicleYawOffset=0,vehiclePitchOffset=0,vehicleLookYaw=0,vehicleLookPitch=0;ULONGLONG vehicleTick=0;
Mat TrackingBase(const Mat& source);
bool AimedSeat(VehicleRole role){return role==VehicleRole::Aimed||role==VehicleRole::PitchAimed;}
Mat VehicleHeading(const Mat& world){
    Mat pitch=Identity();pitch.m[1][1]=pitch.m[2][2]=std::cos(vehiclePitchOffset);
    pitch.m[1][2]=-std::sin(vehiclePitchOffset);pitch.m[2][1]=std::sin(vehiclePitchOffset);
    {
        // Gunner heading/stick offsets belong to the vehicle, not the world
        // horizon. The hull carries all three axes through loops and rolls;
        // the turret's measured rotation remains feedback, avoiding a loop.
        Mat attitude=world;SetPosition(attitude,{});
        return Mul(Mul(pitch,Yaw(vehicleYawOffset)),attitude);
    }
}
Mat VehicleLookBase(const Mat& attached){
    Mat pitch=Identity();pitch.m[1][1]=pitch.m[2][2]=std::cos(vehicleLookPitch);
    pitch.m[1][2]=-std::sin(vehicleLookPitch);pitch.m[2][1]=std::sin(vehicleLookPitch);
    Mat out=Mul(Mul(pitch,Yaw(vehicleLookYaw)),attached);
    SetPosition(out,Position(attached));return out;
}
bool LandLookSeat(const char* name){
    static const char* const seats[]={
#include "LandLookProfiles.inl"
    };
    size_t first=0,last=sizeof(seats)/sizeof(seats[0]);
    while(first<last){const size_t middle=first+(last-first)/2;const int order=strcmp(name,seats[middle]);
        if(order<0)last=middle;else if(order>0)first=middle+1;else return true;}
    return false;
}
bool VehicleObject(void* object){
    auto* table=Value<BYTE*>(object);DWORD flags=0;
    if(!table||!Read(object,4,flags)||(flags&1))return false;
    // Shared object-base interface; accepts a PCO's rotational-bundle parents.
    return Value<void*>(table,24*4)==game+0x31D520&&Value<void*>(table,25*4)==game+0x31D530;
}
bool VehicleTemplateName(void* definition,char (&name)[80]){
    if(Value<void*>(Value<void*>(definition),10*4)!=game+0x25DDD0)return false;
    // MSVC 7.1 string object at +0C includes a 4-byte allocator prefix.
    const unsigned n=Value<unsigned>(definition,0x20),cap=Value<unsigned>(definition,0x24);
    if(!n||n>=sizeof(name)||cap<n||cap>4096)return false;
    const char* data=cap<16?static_cast<const char*>(definition)+0x10:Value<const char*>(definition,0x10);
    if(!Copy(name,data,n+1)||name[n])return false;
    for(unsigned i=0;i<n;++i){char& c=name[i];if(c>='A'&&c<='Z')c+=32;if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'))return false;}return true;
}
bool VehicleName(void* definition,char (&name)[80]){
    return Value<void*>(definition)==game+0x4F25E0&&VehicleTemplateName(definition,name);
}
#include "ToySceneObjects.inl"
#include "ToyVehicleCollision.inl"
#ifdef BF2VR_TOY_CONTACT_QA
#include "../../verification/ContactDriveQA.inl"
#endif
#include "ToyDrawScale.inl"
#include "ToyNameTags.inl"
#include "ToyShadows.inl"
VehicleRole SeatRole(const char* name){
    struct Entry{const char* name;VehicleRole role;};static const Entry entries[]={
#include "VehicleProfiles.inl"
    };
    for(const auto& entry:entries)if(!strcmp(name,entry.name))return entry.role;
    return VehicleRole::Vehicle; // Unprofiled seats retain driving controls and a seat-fixed view.
}
bool VehicleFrame(Mat& frame,float& scale){
    return ToySoldiers::UnitVehicleFrame(frame,scale);
}
bool VehicleFrame(Mat& frame){float scale;return VehicleFrame(frame,scale);}
bool SameVehicle(const VehicleSample& a,const VehicleSample& b){return a.owner==b.owner&&a.weak==b.weak&&a.seat==b.seat&&a.root==b.root&&a.definition==b.definition&&!strcmp(a.name,b.name);}
bool VehicleHasChild(void* seat,const char* wanted){
    // Verified BF2 PCO child getter is MOV EAX,[ECX+30]; RET. Read the list
    // directly, without native calls, creation, or a scan of other vehicles.
    if(Value<void*>(Value<void*>(seat),0xEC)!=game+0x2CFB80)return false;
    void* child=Value<void*>(seat,0x30);
    for(unsigned i=0;child&&i<256;++i){
        // Different child classes (sound, wing, engine, turret) can override
        // object methods. Validate the parent link and template-name getter
        // rather than requiring the occupied PCO's object vtable here.
        if(Value<void*>(child,0x28)!=seat)return false;
        char name[80]{};
        if(VehicleTemplateName(Value<void*>(child,0x14),name)&&!strcmp(name,wanted))return true;
        void* next=Value<void*>(child,0x2C);if(next==child)return false;child=next;
    }
    return false;
}
#include "RoadSeatWeapons.inl"
bool PassengerWeaponProfile(const VehicleSample& s){
    if(s.role!=VehicleRole::Vehicle||s.rolePending)return false;
    // The r133 run shows template+3FE=0 in BOTH Humvee personal-weapon
    // seats, despite isOpenVehicle=1 in their audited game definitions.
    // That runtime flag is not a usable gate for this presentation policy.
    // ReadVehicle already validates the native PCO class, exact template
    // name and local occupied seat. Use the audited passenger allowlist;
    // no drivers, mounted guns or remote cameras are included.
    static const char* const entries[]={
#include "PassengerWeaponProfiles.inl"
    };
    for(const char* entry:entries)if(!strcmp(s.name,entry))return true;
    return false;
}
void ResolveVehicleRole(VehicleSample& sample){
    sample.role=SeatRole(sample.name);sample.roleAttempt=GetTickCount64();
    struct Entry{const char* name;VehicleRole role;const char* child;};
    static const Entry entries[]={
#include "VehicleModProfiles.inl"
    };
    // New exact-name profiles are additive. A second, native-child match
    // protects vanilla expansion names reused for different DZB2 vehicles.
    size_t first=0,last=sizeof(entries)/sizeof(entries[0]);
    while(first<last){
        const size_t middle=first+(last-first)/2;const auto& entry=entries[middle];
        const int order=strcmp(sample.name,entry.name);
        if(order<0)last=middle;else if(order>0)first=middle+1;
        else{
            sample.rolePending=!VehicleHasChild(sample.seat,entry.child);
            if(!sample.rolePending){sample.role=entry.role;sample.roleEvidence=entry.child;}
            return;
        }
    }
}
bool AircraftRootName(const char* name){
    // Separate camera coverage from input roles. Expansion and mod aircraft
    // need hull-relative cameras even when their control role is unprofiled.
    // This exact-name lookup runs only when the occupied seat changes.
    if(SeatRole(name)==VehicleRole::Pilot)return true;
    static const char* const roots[]={
#include "AircraftProfiles.inl"
    };
    for(const char* root:roots)if(!strcmp(name,root))return true;
    return false;
}
#include "RemoteGunner.inl"
bool ReadVehicle(VehicleSample& s){
    if(!vehicleProfile||!LocalAlive())return false;
    void* player=Player();s.weak=Value<void*>(player,0xCC);s.owner=Value<void*>(s.weak,4);
    s.seat=Value<void*>(Value<void*>(player,0x80),4);
    if(!s.owner||!s.seat||s.seat==s.owner||Value<void*>(s.seat)!=game+0x4F2430||!VehicleObject(s.seat))return false;
    s.definition=Value<void*>(s.seat,0x14);
    if(!VehicleName(s.definition,s.name))return false;
    s.root=s.seat;void* ancestors[24]{};unsigned count=0;
    for(;;){
        if(count==24)return false;for(unsigned i=0;i<count;++i)if(ancestors[i]==s.root)return false;ancestors[count++]=s.root;
        void* parent=nullptr;if(!Read(s.root,0x28,parent))return false;if(!parent)break;
        if(!VehicleObject(parent))return false;s.root=parent;
    }
    if(!Read(s.root,0x88,s.world)||!VehicleFrame(s.world,s.rootScale))return false;
    const bool same=SameVehicle(s,vehicleSample);
    if(same){s.bakedSize=vehicleSample.bakedSize;s.toyGroup=vehicleSample.toyGroup;}
    else{
        char hull[80]{};
        if(VehicleName(Value<void*>(s.root,0x14),hull)){s.bakedSize=ToyProfileScale(hull);s.toyGroup=ToyGroup(hull);}
    }
    s.drawRatio=s.toyGroup>=0?toyRequested[s.toyGroup]/s.bakedSize:1.f;
    s.toySize=s.bakedSize*s.rootScale*s.drawRatio;
    // Resolve once per occupied seat. A missing child during construction
    // gets a bounded retry, never a new all-vehicle/per-frame template scan.
    if(same&&(!vehicleSample.rolePending||GetTickCount64()-vehicleSample.roleAttempt<1000)){
        s.role=vehicleSample.role;s.rolePending=vehicleSample.rolePending;
        s.roleAttempt=vehicleSample.roleAttempt;s.roleEvidence=vehicleSample.roleEvidence;
    }else ResolveVehicleRole(s);
    if(same)s.aircraft=vehicleSample.aircraft;
    else if(s.root==s.seat)s.aircraft=AircraftRootName(s.name);
    else{
        char rootName[80]{};
        s.aircraft=VehicleName(Value<void*>(s.root,0x14),rootName)&&AircraftRootName(rootName);
    }
    const bool nativePassenger=PassengerWeaponProfile(s);
    s.roadWeapon=roadActiveSeat.load()==s.seat||
        (nativePassenger&&(same?vehicleSample.roadWeapon:RoadProfile(s.seat))&&Value<unsigned>(s.seat,0x180)==0);
    s.personalWeapon=nativePassenger||s.roadWeapon;
    s.freeLook=s.personalWeapon||(s.role==VehicleRole::Vehicle&&!s.aircraft&&(same?vehicleSample.freeLook:LandLookSeat(s.name)));
    if(RemoteGunnerFor(s.name)){
        // Incomplete remote rigs keep vehicle buttons, but must not reuse a
        // previously valid aiming frame or inherit the distant seat camera.
        s.role=VehicleRole::Vehicle;s.aircraft=false;s.freeLook=s.roadWeapon=s.personalWeapon=false;
        ReadRemoteGunner(s);
    }
    return true;
}
bool PassengerWeaponSeat(void* owner){
    // Cached classification plus LIVE local ownership. Never let the previous
    // passenger seat authorize hands in a driver/turret or after leaving.
    // Held/stowed is a seat policy, not a render-frame validity flag. A camera
    // update or missed frame must not suddenly exclude the weapon's bones.
    if(!owner||owner!=vehicleSample.owner||!vehicleSample.personalWeapon)return false;
    void* player=Player();void* weak=Value<void*>(player,0xCC);
    void* seat=Value<void*>(Value<void*>(player,0x80),4);
    return player&&!Value<BYTE>(player,0xE8)&&weak==vehicleSample.weak&&
        Value<void*>(weak,4)==owner&&seat==vehicleSample.seat&&
        Value<void*>(seat,0x14)==vehicleSample.definition;
}
void* CurrentRoadSeat(void* owner){
    if(!owner)return nullptr;
    void* player=Player();
    if(Value<void*>(Value<void*>(player,0xCC),4)!=owner||Value<BYTE>(player,0xE8))return nullptr;
    void* seat=RoadControlled(player);
    if(!seat||seat==owner)return nullptr;
    if(roadActiveSeat.load()==seat)return seat;
    return vehicleSample.roadWeapon&&PassengerWeaponSeat(owner)?seat:nullptr;
}
bool InventoryOwner(void*& owner,void*& identity){
    if(FootOwner(owner,identity))return true;
    identity=Value<void*>(Player(),0xCC);owner=Value<void*>(identity,4);
    return referenceValid&&LocalAlive()&&Value<void*>(owner)==game+0x4E80F8&&CurrentRoadSeat(owner);
}
float RoomShoulderOffset(const Runtime::Frame& f){
    if(!referenceValid||!f.valid||!f.focused||!Rigid(f.head))return 0;
    void* player=Player();void* life=Value<void*>(player,0xCC);void* owner=Value<void*>(life,4);
    if(!owner||RoadControlled(player)!=owner||Value<void*>(owner,0x28))return 0;
    static SRWLOCK lock=SRWLOCK_INIT;
    static RoomTurn turn{};
    static void* previousOwner=nullptr;
    static std::uint64_t origin=0,generation=0,frame=0;
    static XrTime time=0;
    AcquireSRWLockExclusive(&lock);
    const bool reset=life!=previousOwner||origin!=f.origin||generation!=referenceGeneration||
        !turn.valid||(f.time>time&&f.time-time>150000000);
    if(reset||f.id>frame){
        if(reset)turn={};
        turn.Sample(f.head,f.hands[0].gripValid&&f.hands[1].gripValid,
            Position(f.hands[0].grip),Position(f.hands[1].grip),Tuning().bodyHeadFollow,Heading(reference));
        previousOwner=life;origin=f.origin;generation=referenceGeneration;frame=f.id;time=f.time;
    }
    const float offset=Wrapped(turn.torso-Heading(reference));
    ReleaseSRWLockExclusive(&lock);return offset;
}
#include "VehicleAttachment.inl"
#include "VehicleCameraProfile.inl"
Mat HandPresentationBase(const Mat& native,const Runtime::Frame& sample){
    // Camera freshness still matters for the seat-relative transform.
    if(vehicleViewValid&&vehicleTick&&GetTickCount64()-vehicleTick<150&&PassengerWeaponSeat(Soldier())){
        if(customPair)return customBase;
        Mat world{};
        if(Read(vehicleSample.root,0x88,world)&&VehicleFrame(world))
            return VehicleLookBase(Mul(vehicleLocal,world));
    }
    return FootPresentationBase(native,sample);
}
void ReportVehicleReject(){
    if(!vehicleProfile||!LocalAlive())return;
    void* seat=Value<void*>(Value<void*>(Player(),0x80),4);if(!seat||seat==Soldier())return;
    static ULONGLONG last=0;const auto now=GetTickCount64();if(last&&now-last<5000)return;last=now;
    void* definition=Value<void*>(seat,0x14);
    Log("VEHICLE occupied seat rejected: object=%p table=%p flags=%08X template=%p table=%p nameLength=%u nameCapacity=%u parent=%p",
        seat,Value<void*>(seat),Value<unsigned>(seat,4),definition,Value<void*>(definition),Value<unsigned>(definition,0x20),Value<unsigned>(definition,0x24),Value<void*>(seat,0x28));
}
void UpdateVehicleView(const Mat& native,const Runtime::Frame* tracking=nullptr){
    VehicleSample s;vehicleViewValid=false;
    customPair=false;
    if(!ReadVehicle(s)){ClearCameraOwner();ReportVehicleReject();vehicleSample={};vehicleTick=0;return;}
    IdentifyCamera(s);
    const bool external=cameraView.mode>=3;
    if(external)PrepareCustomView(s,native);
    const bool headAim=Tuning().headAim;
    const bool aimModeChanged=AimedSeat(s.role)&&headAim!=vehicleHeadAim;
    Mat seatWorld{};
    if(RemoteGunnerFor(s.name)){
        // Compare to the resolved native remote camera, never the laptop on
        // the ground. Detached TV-missile/chase views do not steer its guns.
        const float distance=s.remoteCamera?Length(Sub(Position(s.remoteWorld),Position(native))):-1.f;
        const int state=!s.remoteCamera?1:distance>6.f?2:0;
        static void* reportedSeat=nullptr;static int reportedState=-1;
        if(reportedSeat!=s.seat||reportedState!=state){
            Log("REMOTE130 view seat=%s state=%d cameraDistance=%.3f (0=aim-ready 1=rig-pending 2=detached-camera)",s.name,state,distance);
            reportedSeat=s.seat;reportedState=state;
        }
        if(state){vehicleTick=0;return;}
    }else if(!Read(s.seat,0x88,seatWorld)||!VehicleFrame(seatWorld)||Length(Sub(Position(seatWorld),Position(native)))>20.f){vehicleTick=0;return;}
    const bool sameSeat=SameVehicle(s,vehicleSample);
    Mat entry=native;
    const bool authoredSeat=!external&&!s.remoteCamera&&!AimedSeat(s.role);
    if(authoredSeat){
        Mat camera;
        if(NativeAttachmentWorld(RoadSeatCamera(s.seat),s,camera))entry=camera;
        else if(s.seat==s.root||s.freeLook){
            // Open seats can have no camera object. Their seat mount carries
            // the authored facing, including rear-facing passenger seats.
            Vec eye=Position(entry);entry=seatWorld;SetPosition(entry,eye);
        }
    }
    const bool resized=sameSeat&&std::abs(s.toySize-vehicleSample.toySize)>.001f;
    if(!sameSeat||resized||s.role!=vehicleSample.role||s.remoteCamera!=vehicleSample.remoteCamera||aimModeChanged){
        // Acquire the native seat frame relative to the aircraft at entry (or
        // recenter). Recompose it with the LIVE full hull transform each pair.
        // Never level this frame: Euler heading extraction discards pitch/roll
        // and becomes ambiguous when flying vertically or upside down.
        const Mat nativeLocal=Mul(entry,Inverse(s.world));
        vehicleLocal=nativeLocal;
        if(!s.remoteCamera)SetPosition(vehicleLocal,Scale(Position(nativeLocal),s.drawRatio));
        if(!Rigid(vehicleLocal)){vehicleTick=0;return;}
        if(!s.aircraft){
            // A level native land camera entered on a slope contains the
            // inverse hull tilt. Do not preserve that cancellation in the
            // attachment. Keep the seat position and its relative heading.
            const Vec localPosition=Position(vehicleLocal);
            vehicleLocal=Mul(Level(entry),Inverse(Level(s.world)));
            SetPosition(vehicleLocal,localPosition);
        }
        vehicleYawOffset=std::atan2(vehicleLocal.m[2][0],vehicleLocal.m[2][2]);
        const Mat& pitchFrame=aimModeChanged?nativeLocal:vehicleLocal;
        vehiclePitchOffset=(s.remoteCamera||aimModeChanged)?std::atan2(pitchFrame.m[2][1],std::hypot(pitchFrame.m[2][0],pitchFrame.m[2][2])):0;
        vehicleLookYaw=vehicleLookPitch=0;
        Log("VEHICLE47 seat=%s role=%d aircraft=%d seatObject=%p root=%p camera=%s; headset relative to seat",s.name,(int)s.role,s.aircraft?1:0,s.seat,s.root,
            AimedSeat(s.role)?(headAim?"gunner hull attitude":"native turret with free HMD look"):"full seat attitude");
        Log("VEHICLE122 seat=%s profile=%s pendingChild=%d",s.name,s.roleEvidence?s.roleEvidence:"stock/native fallback",s.rolePending?1:0);
        Log("Passenger seat=%s personalWeapon=%d physicalHolster=%d",s.name,s.personalWeapon,s.roadWeapon);
    }
    vehicleHeadAim=headAim;
    vehicleSample=s;
    if(!external&&s.roadWeapon&&s.seat==roadActiveSeat.load()){
        Mat cockpit;
        if(NativeAttachmentWorld(RoadSeatCamera(s.seat),s,cockpit)){
            // The first render callback after a swap can still contain the
            // previous occupant's view. Use the vehicle's active eye point.
            SetPosition(vehicleLocal,Scale(Position(Mul(cockpit,Inverse(s.world))),s.drawRatio));
        }
    }
    const auto hull=ToyHullFrame(s.root,s.world,s.toyGroup,s.bakedSize,s.drawRatio);
    const Mat displayedRoot=s.remoteCamera?s.world:hull.Camera(s.world);
    const Mat attached=Mul(vehicleLocal,displayedRoot);
    vehicleBase=AimedSeat(s.role)?VehicleHeading(s.world):s.freeLook?VehicleLookBase(attached):attached;
    SetPosition(vehicleBase,Position(attached));
    // Detached missile/third-person cameras must not steer a occupied gun.
    const Mat displayCamera=s.remoteCamera?native:hull.Camera(native);
    if(!authoredSeat&&!s.remoteCamera&&Length(Sub(Position(vehicleBase),Position(displayCamera)))>4.f){vehicleTick=0;return;}
    // The turret's camera can orbit its hinge. Follow its CURRENT position.
    // With head aiming On its rotation is feedback only; with it Off the
    // native turret also carries the view orientation.
    if(AimedSeat(s.role)){
        if(headAim)SetPosition(vehicleBase,Position(displayCamera));
        else{
            // Native mouse/HOTAS controls already rotate the mounted camera.
            // Follow its LIVE rotation as well as position; HMD/eye offsets
            // are composed once in BeginEye. Vehicle() returns no head-aim
            // correction in this mode, so looking around cannot fight the
            // joystick or feed the rotating camera back into turret aiming.
            // Shared by stock/mod mounted seats, without vehicle-specific
            // turret transforms. Existing detached-camera guards stay above.
            vehicleBase=displayCamera;
        }
    }
    vehicleNative=native;vehicleTick=GetTickCount64();vehicleViewValid=Rigid(vehicleBase);
    if(!sameSeat&&tracking&&tracking->focused&&vehicleViewValid){
        reference=Level(tracking->head);++referenceGeneration;
    }
    if(!external&&vehicleViewValid)PrepareCustomView(s,vehicleBase);
}
bool InstallVehicle(){
    const BYTE control[]={0x8B,0x81,0x80,0,0,0,0x85,0xC0,0x53,0xB3,1};
    const BYTE world[]={0x56,0x8B,0xF1,0x8B,0x46,4,0x25,0,0x80,8,0};
    const BYTE name[]={0x8D,0x41,0x0C,0xC3};
    const BYTE child[]={0x8B,0x41,0x30,0xC3};
    return Match(game+0xFEF90,control,sizeof(control))&&Match(game+0x31DB50,world,sizeof(world))&&Match(game+0x25DDD0,name,sizeof(name))&&
        Match(game+0x2CFB80,child,sizeof(child))&&Value<void*>(game,0x4F2430+0xEC)==game+0x2CFB80&&
        Value<void*>(game,0x1FA237)==game+0x4F2430&&Value<void*>(game,0x1FBE66)==game+0x4F25E0&&
        Value<void*>(game,0x4F2430+24*4)==game+0x31D520&&Value<void*>(game,0x4F2430+25*4)==game+0x31D530&&
        Value<void*>(game,0x4F2430+32*4)==game+0x31DB50&&Value<void*>(game,0x4F25E0+10*4)==game+0x25DDD0;
}
SceneFunction originalScene=nullptr;
using NativePresent=bool(__thiscall*)(void*,unsigned);NativePresent originalPresent=nullptr;
void* deferredRenderer=nullptr;unsigned deferredPresentMode=0;
using CameraSetter=bool(__thiscall*)(void*,const Mat*);CameraSetter originalSetter=nullptr;
using ProjectionBuilder=void(__thiscall*)(void*);ProjectionBuilder originalProjection=nullptr;
struct ViewSave {void* object=nullptr;BYTE bytes[0x418]{};Mat source{},eye{},projection{};float nearZ=.07f,farZ=8000,eyeNear=.07f,cullFov=1.6f,aspect=1;};
#include "ViewDistanceNative.inl"
#include "MapAtmosphere.inl"
ViewSave views[2];Runtime::Frame pairFrame{};bool pair=false,eyeActive=false;int activeEye=-1;
ToySoldiers::Frame toyFrame{};
ToySoldiers::Frame LocalToyFrame(){
    const float size=LocalToySize();
    if(size==1.f)return {};
    Mat world{};void* owner=nullptr;void* life=nullptr;
    if(!FootOwner(owner,life)||!Read(owner,0x88,world)||!Rigid(world))return {};
    Vec feet=Position(world);
    feet.y-=1.f; // Retail coll-soldier-pivot-height above the feet.
    return {feet,size};
}
FiringShake::Kick firingShakePair{};
bool shellPairActive=false;
Mat TrackingBase(const Mat& source){return customPair?customBase:vehicleViewValid?vehicleBase:FootPresentationBase(source,pairFrame);}
bool scopePass=false;
#include "NightVisionHistory.inl"
#include "ImmersiveDriving.inl"
bool SkipMountedSight(void* packet);
bool SkipCabinGlass(void* packet);
void SubmitCabinExterior(unsigned,unsigned,unsigned);
void* CabinDriverToHide();
void* HelmetBodySource();
void* HelmetBodyOwner();
bool DrawSwappedWeapon(void*,void*);
#include "NativeBody.inl"
#include "InventoryWorld.inl"
#include "HelmetView.inl"
#include "MountedSight.inl"
void ApplyLens(const ViewSave& v){
    const float delta=(scopePass&&v.object==views[1].object?5.f:v.farZ)-v.eyeNear;
    if(Value<float>(v.object,0x24)==v.cullFov&&Value<float>(v.object,0x28)==v.eyeNear&&Value<float>(v.object,0x2C)==delta&&Value<float>(v.object,0x30)==v.aspect)return;
    Copy(static_cast<BYTE*>(v.object)+0x24,&v.cullFov,4);Copy(static_cast<BYTE*>(v.object)+0x28,&v.eyeNear,4);Copy(static_cast<BYTE*>(v.object)+0x2C,&delta,4);Copy(static_cast<BYTE*>(v.object)+0x30,&v.aspect,4);
    const DWORD dirty=15;const BYTE yes=1;Copy(static_cast<BYTE*>(v.object)+0x428,&dirty,4);Copy(static_cast<BYTE*>(v.object)+0x42C,&yes,1);Copy(static_cast<BYTE*>(v.object)+0x42D,&yes,1);
}
bool __fastcall SetCamera(void* self,void*,const Mat* value){
    if(eyeActive)for(auto& v:views)if(self==v.object){ApplyLens(v);return originalSetter(self,&v.eye);}
    return originalSetter(self,value);
}
void __fastcall BuildProjection(void* self,void*){
    if(eyeActive)for(const auto& v:views)if(self==v.object){ApplyLens(v);break;}
    const DWORD wasDirty=Value<DWORD>(self,0x428);originalProjection(self);
    if(eyeActive)for(auto& v:views)if(self==v.object){
        Mat existing{};Read(self,0x13C,existing);
        if((wasDirty&1)||memcmp(&existing,&v.projection,sizeof(Mat))!=0){
            Copy(static_cast<BYTE*>(self)+0x13C,&v.projection,sizeof(Mat));DWORD dirty=(Value<DWORD>(self,0x428)|14u)&~1u;Copy(static_cast<BYTE*>(self)+0x428,&dirty,4);
            const BYTE yes=1;Copy(static_cast<BYTE*>(self)+0x42C,&yes,1);Copy(static_cast<BYTE*>(self)+0x42D,&yes,1);
        }return;
    }
}
#include "ModelDetailNative.inl"
bool DrawNativeScene(void* self,unsigned a,unsigned b,unsigned c){
    const auto& detail=ModelDetail::Requested();
    if(detail.highestModels||highestModelsEnabled)SyncHighestModels(detail.highestModels);
    if(detail.highestScenery||highestSceneryEnabled)SyncHighestScenery(detail.highestScenery);
    if(detail.enabled||detail.scenery||detail.highestScenery)return DrawWithModelDetail(self,a,b,c);
    return CleanVR::DrawScene(originalScene,self,a,b,c);
}
bool __fastcall SceneHook(void* self,void*,unsigned a,unsigned b,unsigned c){
    if(toyDrawing)return DrawNativeScene(self,a,b,c);
    BeginToyDraws();
    __try{return DrawNativeScene(self,a,b,c);}
    __finally{RestoreToyDraws();}
}
bool __fastcall PresentHook(void* self,void*,unsigned mode){
    // BF2's native function calls IDirect3DSwapChain9::Present directly at
    // +5AB6 (and +5BA7 on retry); RFX's device Present wrapper never sees it.
    // Respect the native already-presented flag and explicit skip mode.
    if(mode==3||Value<BYTE>(self,0x101))return originalPresent(self,mode);
    if(CleanVR::BeforeNativePresent()){
        deferredRenderer=self;deferredPresentMode=mode;
        // Mode 3 performs BF2's ordinary bookkeeping without flipping buffers.
        return originalPresent(self,3);
    }
    return originalPresent(self,mode);
}
bool ValidView(void* view){
    void** table=Value<void**>(view);if(!table)return false;
    return Value<void*>(table,24*4)==render+0x1C3120&&Value<void*>(table,25*4)==render+0x1C2E70&&Value<void*>(table,27*4)==render+0x1C3150&&Value<DWORD>(view,0x18)==0;
}
bool ResolveViews(){
    void* renderer=Class("Renderer");if(!renderer||Value<void*>(renderer)!=render+0x1E0468)return false;
    void* world=Value<void*>(renderer,0xF8);void* weapon=Value<void*>(renderer,0xFC);
    if(world==weapon||!ValidView(world)||!ValidView(weapon))return false;
    views[0].object=world;views[1].object=weapon;return true;
}

using NativeHudDraw=void(__thiscall*)(void*);NativeHudDraw originalHudDraw=nullptr;
bool crosshairProfile=false,gunCrosshairReady=false,gunCrosshairAvailable=true;
bool hideFixedInfantryCrosshair=false; // all living infantry, including equipment
Vec gunCrosshairPoint{};float gunCrosshairRadius=0;
bool hitFeedbackProfile=false,gunHitSampled=false;
float gunHitAlpha=0;DWORD gunHitColor=0x00ffffff;
bool gunCrosshairAiming=false,hitColorProfile=false;
thread_local bool hideInfantryHitPicture=false;
// BF2's HudInformationLayer constructor registers CrossHairColorAlpha with
// float storage at +184. Scope the change to this infantry canvas draw, so
// vehicles, deployment screens and the user's stored color remain native.
// The defib picture has no alpha binding and caches its visibility before
// HUD draw. Skip that named native picture while drawing the VR infantry
// canvas. Works for pictures created before our hook and after map changes.
using HudPictureDraw=void(__thiscall*)(void*,DWORD,DWORD,DWORD,DWORD,DWORD);
HudPictureDraw originalHudPicture=nullptr;
thread_local bool hideDefibHudPicture=false;
thread_local bool hideNativeReflexPictures=false;
thread_local bool hideVehicleFrame=false;
bool ReplaceNativeReflexHud();
// HudManager owns its BottomRight status block at +12C. Its native update
// gets confirmed-hit strength from the local player's HUD data. Never infer
// a hit from trigger input, a fired projectile, or a client-side raycast.
void SampleGunHit(void* hud){
    if(gunHitSampled||!pair||!gunCrosshairReady||!hitFeedbackProfile||!originalHudPicture)return;
    if(Value<void*>(hud)!=game+0x526130)return;
    void* status=Value<void*>(hud,0x12C);BYTE show=0;float alpha=0;
    if(Value<void*>(status)!=game+0x534078||!Read(status,0xEB,show)||show>1||
       !Read(status,0xFC,alpha)||!std::isfinite(alpha)||alpha<0||alpha>1.001f)return;
    gunHitAlpha=show?std::min(1.f,alpha):0;gunHitSampled=true;
}

void __fastcall HudPictureHook(void* self,void*,DWORD a,DWORD b,DWORD c,DWORD d,DWORD e){
    if((hideDefibHudPicture||hideInfantryHitPicture||hideNativeReflexPictures||hideVehicleFrame)&&Value<void*>(self)==game+0x535128){
        // Read the bounded node name, not a cached object pointer that could
        // outlive its map. The builder appends "PictureNode" to the HUD name.
        char name[96]{};const char* text=Value<const char*>(self,0x18);
        unsigned length=0;
        for(;length<sizeof(name)-1;++length)if(!Read(text,length,name[length])||!name[length])break;
        if(hideVehicleFrame&&NativeVehicleDecorativePicture(name)){
            static bool reported=false;if(!reported){reported=true;Log("HUD186 CROWS decorative frame hidden; aiming/status/direction elements retained");}return;
        }
        if(hideNativeReflexPictures&&NativeOpticPicture(name)){
            static unsigned reports=0;if(reports++<8)Log("HUD186 duplicate native optic picture skipped: %s; native ADS retained",name);
            return;
        }
        if(hideDefibHudPicture&&!strcmp(name,"DefibrillatorCrosshairPictureNode")){
            static bool reported=false;if(!reported){reported=true;Log("HUD53 native defibrillator crosshair picture skipped");}return;
        }
        static const char suffix[]="HitIndicationPictureNode";
        if(hideInfantryHitPicture&&length>=sizeof(suffix)-1&&
           !strcmp(name+length-(sizeof(suffix)-1),suffix)){
            static bool reported=false;if(!reported){reported=true;Log("HIT83 native infantry hit picture replaced at tracked gun crosshair");}return;
        }
    }
    originalHudPicture(self,a,b,c,d,e);
}
bool InstallDefibHud(){
    const BYTE draw[]={0x55,0x8B,0xEC,0x81,0xEC,0xB0,1,0,0};
    const BYTE name[]={0x8B,0x4D,8,0xE8,0x1D,0xAE,0xF8,0xFF,0x89,7};
    if(Value<void*>(game,0x535128+26*4)!=game+0x3ACAB0||!Match(game+0x3ACF9B,name,sizeof(name)))return false;
    return Jump(game+0x3ACAB0,draw,sizeof(draw),(void*)&HudPictureHook,(void**)&originalHudPicture);
}
void DrawNativeHud(void* self){
    void* layer=pair&&crosshairProfile&&(gunCrosshairReady||hideFixedInfantryCrosshair)?Class("HudInformationLayer"):nullptr;
    float saved=0;bool hidden=false;
    if(Value<void*>(layer)==game+0x49E968&&Read(layer,0x184,saved)&&std::isfinite(saved)&&saved>=0&&saved<=1){
        const float zero=0;hidden=Copy(static_cast<BYTE*>(layer)+0x184,&zero,sizeof(zero));
    }
    // Same RGB variables used by BF2's HitIndicationPictureNode. Read the
    // live profile values so custom in-game colors work as well as defaults.
    if(hitColorProfile&&Value<void*>(layer)==game+0x49E968){
        float rgb[3]{};bool valid=true;
        for(unsigned i=0;i<3;++i)valid=Read(layer,0x178+i*4,rgb[i])&&std::isfinite(rgb[i])&&rgb[i]>=0&&rgb[i]<=1.001f&&valid;
        if(valid)gunHitColor=(DWORD(std::min(1.f,rgb[0])*255.f+.5f)<<16)|
            (DWORD(std::min(1.f,rgb[1])*255.f+.5f)<<8)|DWORD(std::min(1.f,rgb[2])*255.f+.5f);
    }
    SampleGunHit(self);
    const bool previous=hideDefibHudPicture,previousHit=hideInfantryHitPicture,previousReflex=hideNativeReflexPictures,previousVehicle=hideVehicleFrame;
    hideDefibHudPicture=hidden;
    hideInfantryHitPicture=pair&&gunCrosshairReady&&gunHitSampled;
    hideNativeReflexPictures=ReplaceNativeReflexHud();
    hideVehicleFrame=VehicleHud();
    originalHudDraw(self);hideDefibHudPicture=previous;hideInfantryHitPicture=previousHit;hideNativeReflexPictures=previousReflex;hideVehicleFrame=previousVehicle;
    if(hidden)Copy(static_cast<BYTE*>(layer)+0x184,&saved,sizeof(saved));
}
void __fastcall HudDrawHook(void* self,void*){
    if(scopePass||(eyeActive&&shellPairActive))return;
    // The isolated HUD uses the same restored mono camera in either eye.
    // Reuse the first successful canvas for the second replay of this frame.
    // If isolation failed, retain native drawing rather than hiding the HUD.
    if(eyeActive&&activeEye==1&&CleanVR::ReuseHud())return;
    const double drawStart=FrameClockMs();
    const bool captured=eyeActive&&CleanVR::BeginHud();
    static unsigned reports=0;if(reports++<4)Log("HUD draw boundary: stereo=%d isolated=%d",eyeActive?1:0,captured?1:0);
    if(!captured){DrawNativeHud(self);CleanVR::RecordHudDraw(FrameClockMs()-drawStart);return;}
    // The UI canvas is mono. World-camera getters used by HUD widgets must
    // not inherit either asymmetric eye projection. Save the current eye,
    // draw the original canvas into the isolated target, then restore it.
    BYTE saved[2][0x418];bool copied=true;
    for(int i=0;i<2;++i)copied=Copy(saved[i],static_cast<BYTE*>(views[i].object)+0x18,sizeof(saved[i]))&&copied;
    if(copied){
        eyeActive=false;
        for(auto& v:views){Copy(static_cast<BYTE*>(v.object)+0x18,v.bytes,sizeof(v.bytes));originalProjection(v.object);}
    }
    DrawNativeHud(self);
    if(copied){for(int i=0;i<2;++i)Copy(static_cast<BYTE*>(views[i].object)+0x18,saved[i],sizeof(saved[i]));eyeActive=true;}
    CleanVR::EndHud();
    CleanVR::RecordHudDraw(FrameClockMs()-drawStart);
}
bool InstallHudDraw(){
    // BF2 HudManager table slot 7 -> +34F110 -> root canvas slot 20. The
    // 7-byte cmp has no relative branch and is safe in the trampoline.
    const BYTE entry[]={0x83,0x3D,0x58,0x73,0x98,0,0};
    const BYTE rootDraw[]={0x8B,0x8E,0xF4,0,0,0,0x8B,0x11,0x5E,0xFF,0x62,0x50};
    if(Value<void*>(game,0x526130+7*4)!=game+0x34F110||!Match(game+0x34F14B,rootDraw,sizeof(rootDraw)))return false;
    if(!Jump(game+0x34F110,entry,sizeof(entry),reinterpret_cast<void*>(&HudDrawHook),reinterpret_cast<void**>(&originalHudDraw)))return false;
    const BYTE alphaStorage[]={0x8D,0x86,0x84,1,0,0,0x50,0x8D,0x4D,0xE4,0x51,0x8B,0xCE};
    crosshairProfile=Value<void*>(game,0x6ACF1)==game+0x49ED78&&
        Match(game+0x6ACFE,alphaStorage,sizeof(alphaStorage))&&
        Value<void*>(game,0x49E968+10*4)==game+0x664E0;
    const BYTE redStorage[]={0x8D,0x86,0x78,1,0,0},greenStorage[]={0x8D,0x86,0x7C,1,0,0},blueStorage[]={0x8D,0x86,0x80,1,0,0};
    hitColorProfile=crosshairProfile&&Match(game+0x6AC83,redStorage,sizeof(redStorage))&&
        Match(game+0x6ACAC,greenStorage,sizeof(greenStorage))&&Match(game+0x6ACD5,blueStorage,sizeof(blueStorage));
    Log("AIM84 native crosshair alpha profile=%d hit RGB profile=%d",crosshairProfile?1:0,hitColorProfile?1:0);
    const BYTE hitOwner[]={0x89,0x86,0x2C,1,0,0};
    const BYTE hitAlpha[]={0x8D,0x86,0xFC,0,0,0,0x50,0x8D,0x45,0xC8,0x50,0xFF,0x52,0x28};
    const BYTE hitShow[]={0x8D,0x86,0xEB,0,0,0,0x50,0x8D,0x45,0xC8,0x50,0xFF,0x52,0x10};
    const BYTE hitUpdate[]={0xD9,0x9E,0xFC,0,0,0};
    hitFeedbackProfile=Match(game+0x35710B,hitOwner,sizeof(hitOwner))&&
        Value<void*>(game,0x3A5B4F)==game+0x534078&&
        Value<void*>(game,0x3A6500)==game+0x534A20&&
        Value<void*>(game,0x3A754A)==game+0x534218&&
        Match(game+0x3A6515,hitAlpha,sizeof(hitAlpha))&&
        Match(game+0x3A755F,hitShow,sizeof(hitShow))&&
        Match(game+0x3A5648,hitUpdate,sizeof(hitUpdate));
    Log("HIT83 native confirmed-hit profile=%d; gun-aligned feedback, vehicle HUD unchanged",hitFeedbackProfile?1:0);
    Log("HUD draw isolation installed: BF2+34F110 native canvas -> shared OpenXR HUD");return true;
}

// BF2's deployment GUI is separate from the Flash frontend. Resolve the
// current HUD/root every time; never reuse an object after a map transition.
struct HudTarget{void* root=nullptr;void* pointer=nullptr;float left=0,top=0,width=0,height=0;};
bool hudInstalled=false;
bool Hud(HudTarget& target,bool interactive=true){
    if(!hudInstalled||FrontendActive())return false;
    void* hud=Class("HudManager");
    if(Value<void*>(hud)!=game+0x526130||Value<BYTE>(hud,0x248)!=1)return false;
    if(interactive){using Query=bool(__thiscall*)(void*);if(!reinterpret_cast<Query>(game+0x3513A0)(hud))return false;}
    target.root=Value<void*>(hud,0xF4);target.pointer=Value<void*>(target.root,0x20);
    if(Value<void*>(target.root)!=game+0x535410||Value<void*>(target.pointer)!=game+0x5493A8||Value<BYTE>(target.pointer,0x10)!=1)return false;
    target.left=Value<float>(target.root,4);target.top=Value<float>(target.root,8);target.width=Value<float>(target.root,12);target.height=Value<float>(target.root,16);
    return std::isfinite(target.left+target.top+target.width+target.height)&&target.width>=100&&target.height>=100&&target.width<=8192&&target.height<=8192;
}
// Resolve the named native visibility flag afresh. A map reload may replace
// the layer and its variables; never retain a pointer across that boundary.
bool NativeRadioVisibleRaw(){
    void* layer=Class("HudInformationLayer");
    if(Value<void*>(layer)!=game+0x49E968)return false;
    auto* typed=static_cast<DICE::detail::CHudInformationLayer*>(layer);
    DICE::std::string foot("RadioInterfaceShow"),vehicle("RadioVehicleInterfaceShow");
    return Value<BYTE>(typed->getBoolByName(&foot))==1||Value<BYTE>(typed->getBoolByName(&vehicle))==1;
}
bool NativeRadioVisible(){__try{return NativeRadioVisibleRaw();}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
using HudMove=bool(__thiscall*)(void*,void*,float,float);HudMove hudMove=nullptr;
using HudUpdate=bool(__thiscall*)(void*,float);HudUpdate hudUpdate=nullptr;
using HudDown=bool(__thiscall*)(void*,int,int,int);using HudUp=bool(__thiscall*)(void*,int,int);
struct PointerRequest{bool valid=false,pressed=false;float u=0,v=0;ULONGLONG tick=0;std::uint64_t serial=0;bool radioOnly=false;};
std::uint64_t radioPointerConsumed=0;
ULONGLONG radioOverlayTick=0; // presentation grace until native Q closes after trigger release
PointerRequest pointerRequest{};SRWLOCK pointerLock=SRWLOCK_INIT;
// BF2+3AD450 sets the HUD orthographic camera to 800x600, centered on zero.
// The root rectangle describes layout, not the projection's pixel coverage.
void HudCoordinates(float u,float v,float& x,float& y){x=(u-.5f)*800.f;y=(v-.5f)*600.f;}
bool PointerSample(PointerRequest& out){AcquireSRWLockShared(&pointerLock);out=pointerRequest;ReleaseSRWLockShared(&pointerLock);DWORD process=0;GetWindowThreadProcessId(GetForegroundWindow(),&process);return out.valid&&GetTickCount64()-out.tick<=200&&process==GetCurrentProcessId()&&(!out.radioOnly||(LocalAlive()&&NativeRadioVisible()));}
bool __fastcall HudMoveHook(void* self,void*,void* root,float x,float y){
    PointerRequest request;HudTarget target;
    if(PointerSample(request)&&Hud(target)&&target.root==root&&target.pointer==self){HudCoordinates(request.u,request.v,x,y);}
    return hudMove(self,root,x,y);
}
bool __fastcall HudUpdateHook(void* root,void*,float delta){
    static void* lastRoot=nullptr;static void* lastPointer=nullptr;static bool held=false;static std::uint64_t consumed=0;
    HudTarget target;PointerRequest request;
    if(Hud(target)&&target.root==root){
        if(lastRoot!=root||lastPointer!=target.pointer){lastRoot=root;lastPointer=target.pointer;held=false;consumed=0;
            Log("POINTER187 layout=(%.1f %.1f %.1f %.1f); VR input drives the native cursor; duplicate deployment marker removed",target.left,target.top,target.width,target.height);
        }
        const bool fresh=PointerSample(request);
        if(fresh&&consumed!=request.serial){
            float x=0,y=0;HudCoordinates(request.u,request.v,x,y);
            hudMove(target.pointer,root,x,y);
            if(request.pressed!=held){
                if(request.pressed)reinterpret_cast<HudDown>(game+0x42A2D0)(root,1,1,1);else reinterpret_cast<HudUp>(game+0x42A2E0)(root,1,1);
                held=request.pressed;Log("HUD pointer %s u=%.3f v=%.3f",held?"press":"release",request.u,request.v);
            }
            consumed=request.serial;
            if(request.radioOnly&&request.pressed){
                AcquireSRWLockExclusive(&pointerLock);radioPointerConsumed=request.serial;ReleaseSRWLockExclusive(&pointerLock);
            }
        }else if(!fresh&&held){reinterpret_cast<HudUp>(game+0x42A2E0)(root,1,1);held=false;}
    }else if(root==lastRoot){
        if(held&&Hud(target,false)&&target.root==root&&target.pointer==lastPointer)reinterpret_cast<HudUp>(game+0x42A2E0)(root,1,1);
        held=false;consumed=0;lastRoot=lastPointer=nullptr;
    }
    return hudUpdate(root,delta);
}
bool InstallHud(){
    const BYTE move[]={0x55,0x8B,0xEC,0x83,0xEC,8};const BYTE update[]={0x55,0x8B,0xEC,0xD9,0x45,8};
    const BYTE query[]={0x56,0x8B,0xF1,0x8B,6,0xFF,0x90,0xC4,0,0,0,0x84,0xC0,0x75,0x1D};
    const BYTE down[]={0x55,0x8B,0xEC,0x8B,0x51,0x20,0x5D,0xE9,0x14,0xEB,0xFF,0xFF};
    const BYTE up[]={0x55,0x8B,0xEC,0x8B,0x51,0x20,0x5D,0xE9,0x34,0xEB,0xFF,0xFF};
    const BYTE canvasWidth[]={0x68,0,0,0x48,0x44,0xFF,0x52,0x50};
    const BYTE canvasHeight[]={0x68,0,0,0x16,0x44,0xFF,0x50,0x58};
    const BYTE cursorPosition[]={0x8D,0x41,0x38,0xC3};
    if(!Match(game+0x3AD488,canvasWidth,sizeof(canvasWidth))||!Match(game+0x3AD498,canvasHeight,sizeof(canvasHeight))||
       !Match(game+0x282BA0,cursorPosition,sizeof(cursorPosition)))return false;
    if(!Match(game+0x3513A0,query,sizeof(query))||!Match(game+0x42A2D0,down,sizeof(down))||!Match(game+0x42A2E0,up,sizeof(up))||
       Value<void*>(game,0x526130+12*4)!=game+0x3513A0||Value<void*>(game,0x535410+19*4)!=game+0x3AD100||Value<void*>(game,0x5493A8+18*4)!=game+0x429000)return false;
    if(!Jump(game+0x429000,move,6,reinterpret_cast<void*>(&HudMoveHook),reinterpret_cast<void**>(&hudMove)))return false;
    if(!Jump(game+0x3AD100,update,6,reinterpret_cast<void*>(&HudUpdateHook),reinterpret_cast<void**>(&hudUpdate)))return false;
    hudInstalled=true;Log("HUD deployment pointer installed: native canvas coordinates and button edges");return true;
}

// BF2+21F801 calls the native 1P finalizer while ECX is the soldier and
// EBX is its selected inventory object. The caller binds bone 54 to that
// exact object at +21F86B immediately afterward. No draw-size classification.
using Finalizer=void(__thiscall*)(void*,float);Finalizer originalFinalize=nullptr;
void* handOwner=nullptr;void* handWeapon=nullptr;void* handRig=nullptr;void* handPassengerSeat=nullptr;int handSlot=-1;
HandBinding binding{};Mat palmRight{},palmLeft{};bool palms=false,wasSupport=false;
bool handWireLauncher=false,handStinger=false;
HandAimState handAim{};std::uint64_t handOrigin=0;std::int64_t handPoseTime=0;
unsigned handsApplied=0;const char* lastHandStatus=nullptr;
struct FireFrame {
    float recoilPitch=0,recoilYaw=0,recoilBack=0;
    void* owner=nullptr;void* weapon=nullptr;void* rig=nullptr;void* identity=nullptr;int slot=-1;
    // trackingBase includes the solve-time reference inverse and its scaled
    // translation. It maps a tracked pose (translation in game units) to world.
    Mat camera{},trackingBase{},nativeWeapon{},trackedWeapon{},native[70]{},rightPalm{},leftPalm{};
    HandBinding gripBinding{};bool palmsValid=false,supporting=false,akFamily=false,defibrillator=false,wireLauncher=false,stinger=false,emptyHands=false;
    HandAimState aimState{};
    // Same contact for detailed 1P fingers and the connected 3P wrist.
    // Magazine poses are grip-local; charging poses are rifle-local.
    Mat leftContact[21]{},weaponFromLeft{};int contactKind=0;
    std::uint64_t frame=0,origin=0;ULONGLONG tick=0;
} fire;
SRWLOCK fireLock=SRWLOCK_INIT;
bool PreferRoadForegrip(const Runtime::Frame& f,void* owner,float wheelDistance){
    if(!owner||!f.hands[0].gripValid||!f.hands[0].aimValid||!f.hands[1].gripValid||!f.hands[1].aimValid)return false;
    AcquireSRWLockShared(&fireLock);
    const bool valid=fire.owner==owner&&fire.identity==Value<void*>(Player(),0xCC)&&fire.weapon&&
        fire.slot==Value<int>(owner,0x1E0)&&Value<void*>(fire.weapon,0x28)==owner&&!fire.emptyHands&&fire.gripBinding.leftReady&&
        fire.origin==f.origin&&fire.frame<=f.id&&f.id-fire.frame<=2&&GetTickCount64()-fire.tick<150;
    const bool alreadyHeld=fire.supporting;
    const Mat left=fire.gripBinding.left,right=fire.gripBinding.right,palm=fire.rightPalm;
    const bool palmsValid=fire.palmsValid;
    ReleaseSRWLockShared(&fireLock);
    if(!valid)return false;
    if(alreadyHeld)return true;
    // Compare both targets in the current tracking sample. Passing the
    // wheel with a held fore-end must never transfer a hand to the wheel.
    Mat aim=f.hands[1].aim,grip=f.hands[1].grip;
    const float units=Config().units;
    SetPosition(aim,Scale(Position(aim),units));SetPosition(grip,Scale(Position(grip),units));
    return ForegripCloser(left,right,palm,palmsValid,Scale(Position(f.hands[0].grip),units),grip,aim,wheelDistance);
}
#include "ManualReload.inl"
bool InventoryGearSupported();
void ResetBoltSupport();
int UpdateBoltSupport(const Runtime::Frame&,void*,void*,bool,bool,bool,bool);
#include "BodyInventory.inl"
PVOID volatile defibWeaponPublished=nullptr;
PVOID volatile knifeWeaponPublished=nullptr;
bool KnifeFirePolicy(void* owner,float& primary,float& secondary);
bool KnifeThrowContact(void* owner,void* identity,void* weapon,Vec from,Vec to,Vec velocity,ULONGLONG now);
int KnifeNativeLaunch(void* weapon,Mat& launch,Vec& velocity);
void KnifeNativeCreated(void* weapon,void* object);
bool DefibNativeLaunch(void* weapon,Mat& launch,Vec& velocity);
void DefibNativeCreated(void* weapon,void* object);
#include "GadgetGrips.inl"
#include "PalmCarryGrips.inl"
#include "PhysicalC4.inl"
#include "SurvivalSentryCarry.inl"
void CombatShotCreated(void* component,void* weapon,void* projectile);
void VisualRecoilShotCreated(void* component,void* weapon,void* projectile);
void ShellShotCreated(void* component,void* weapon,void* projectile,const Vec* velocity);
#include "PhysicalInventory.inl"
#ifdef BF2VR_ROAD_SEAT_QA
#include "../../verification/RoadSeatCheck.inl"
#endif
#include "CombatHaptics.inl"
#include "VisualRecoil.inl"
#include "TankShellCamera.inl"
float VisualRecoilStepSeconds(){
    const auto now=GetTickCount64();
    // Same main-thread native fixed step already observed for smooth flight.
    // Real-time presentation deliberately stays responsive during slow motion.
    if(sniperMotionProfile&&sniperPhase.valid&&sniperPhase.thread==GetCurrentThreadId()&&
       now>=sniperPhase.wall&&now-sniperPhase.wall<=150)return sniperPhase.step;
    return 1.f/30.f; // supported BF2 default, also the safe unavailable-clock fallback
}
#include "BoltSupport.inl"
#include "NativeInventoryGear.inl"
#include "SniperMuzzleCapture.inl"
#include "SniperCinematicCapture.inl"
HandTargets Targets(const Mat& camera,const Mat& body,const Runtime::Frame& sample,const Mat& rp,const Mat& lp,bool palmValid,bool support,bool radio=false){
    // Level in world space first, then express the stable frame in rig space.
    // Level(local camera) would inherit body pitch/roll when transformed back.
    const Mat anchor=Mul(HandPresentationBase(Mul(camera,body),sample),Inverse(body));const auto& right=sample.hands[1];const auto& left=sample.hands[0];
    const float shoulderYaw=RoomShoulderOffset(sample);
    HandTargets target{};target.torso=Mul(Yaw(shoulderYaw),anchor);target.head=Compose(anchor,reference,sample.head,Config().units);
    if(shoulderYaw!=0)target.armTurn=Mul(Inverse(anchor),target.torso);
    target.rightGrip=Compose(anchor,reference,right.grip,Config().units);target.rightAim=Compose(anchor,reference,right.aim,Config().units);target.rightValid=right.gripValid&&right.aimValid;
    target.leftValid=left.gripValid&&left.aimValid;if(target.leftValid){target.leftGrip=Compose(anchor,reference,left.grip,Config().units);target.leftAim=Compose(anchor,reference,left.aim,Config().units);}
    target.palmsValid=palmValid;target.rightPalm=rp;target.leftPalm=lp;target.supportPressed=left.squeeze>(support?.35f:.65f);
    if(vehicleViewValid&&vehicleSample.roadWeapon&&Tuning().immersiveDriving){
        DrivingState d{};AcquireSRWLockShared(&drivingLock);d=driving;ReleaseSRWLockShared(&drivingLock);
        if(LiveDriving(d,GetTickCount64())){
            Mat palm;const Mat intoBody=Inverse(body);
            if(WheelPalm(d,vehicleSample,0,palm)){target.leftGrip=Mul(palm,intoBody);target.supportPressed=false;}
            if(WheelPalm(d,vehicleSample,1,palm))target.rightGrip=Mul(palm,intoBody);
        }
    }
    target.frame=sample.id;target.origin=sample.origin;target.time=sample.time;
    target.virtualStock=Tuning().virtualStock;
    target.aimSmoothing=Tuning().aimSmoothing;
    void* local=Soldier();void* selected=InventoryItem(local,Value<int>(local,0x1E0));
    char sniperName[80]{};
    target.sniperStabilization=Tuning().sniperStabilization&&VehicleTemplateName(Value<void*>(selected,0x14),sniperName)&&SniperProfileMatches(sniperName,nullptr);
    target.sniperStability=Tuning().sniperStability*.01f;
    target.aimWeapon=reinterpret_cast<std::uintptr_t>(selected);
    target.freeHands=InventoryStowed(local)||PalmCarry(selected)||(c4Profile&&IsPhysicalC4(selected));
    if(target.freeHands||ReloadHandsFree(target))target.supportPressed=false;
    SentryHandTarget(target,body);target.wasSupporting=support;
    if(radio){
        // Radio selection needs independent controller wrists, even if the
        // support grip was held when Q opened. Do not carry a foregrip/pump
        // constraint into this visual pose; normal gun bindings remain intact.
        target.supportPressed=false;target.wasSupporting=false;
        target.pumpPose=false;target.pumpAimWeight=0;target.virtualStock=false;
    }
    return target;
}
#include "PhysicalDefib.inl"
#include "PhysicalKnife.inl"
#include "LauncherGuidance.inl"
#include "StingerGuidance.inl"
#include "GunCrosshair.inl"
#include "GunScope.inl"
#include "NativeScopeAds.inl"
bool ReadBodyHandTargets(void* owner,const Mat& nativeWorld,const Runtime::Frame& frame,Mat& camera,Mat& leftPalm,Mat& rightPalm,Vec wrists[2],bool& chargingContact,void*& selectedWeapon,bool& akSupport){
    chargingContact=false;selectedWeapon=nullptr;akSupport=false;
    FireFrame pose{};AcquireSRWLockShared(&fireLock);pose=fire;ReleaseSRWLockShared(&fireLock);
    const bool menu=MenuActive(),radio=menu&&RadioOverlayActive(),empty=InventoryStowed(owner);
    if(!Config().hands||!referenceValid||!frame.focused||(menu&&!radio)||pose.owner!=owner||
       pose.identity!=Value<void*>(Player(),0xCC)||pose.emptyHands!=empty||Value<void*>(owner,0x288)!=pose.rig||
       (!empty&&(!pose.weapon||Value<int>(owner,0x1E0)!=pose.slot||Value<void*>(pose.weapon,0x28)!=owner))||
       pose.origin!=frame.origin||pose.frame>frame.id||frame.id-pose.frame>2||GetTickCount64()-pose.tick>150||
       !pose.gripBinding.valid||!pose.palmsValid||!frame.hands[0].gripValid||!frame.hands[0].aimValid||
       !frame.hands[1].gripValid||!frame.hands[1].aimValid)return false;
    // The working 1P pose is valid during equip too. rightReady gates binding
    // stabilization/support; waiting for it here swapped meshes for ~1 second.
    // Retain all owner/slot/freshness guards, and leave gameplay firing alone.
    Mat solved[70];bool supporting=false;
    HandTargets target=Targets(pose.native[0],nativeWorld,frame,pose.rightPalm,pose.leftPalm,true,pose.supporting,radio);
    if(pose.defibrillator&&Tuning().physicalDefib)ComfortablePaddles(target);
    if(!SolveHands(pose.native,pose.gripBinding,target,solved,supporting,&pose.aimState))return false;
    bool contactApplied=false;
    if(!radio&&!target.freeHands&&pose.contactKind&&(frame.hands[pose.contactKind==4?1:0].trigger>.40f||target.supportPressed)&&ReloadContactHeld(owner,pose.weapon,pose.contactKind)){
        const Mat& anchor=pose.contactKind==1?target.leftGrip:solved[54];
        Mat contact[21];for(int i=0;i<21;++i)contact[i]=Mul(pose.leftContact[i],anchor);
        if(!(pose.contactKind==4?SolveRightContact(pose.native,target,contact,solved):SolveLeftContact(pose.native,target,contact,solved)))return false;
        contactApplied=true;
    }
    if(Tuning().visualWeaponRecoil&&!radio&&!empty&&(!contactApplied||(target.pumpPose&&pose.contactKind==2)))
        ApplyVisualWeaponRecoil(target,supporting,pose.recoilPitch,pose.recoilYaw,pose.recoilBack,solved);
    // wrist = wristFromPalm * palm, so palm = inverse(wristFromPalm) * wrist.
    Mat leftBinding=pose.leftPalm,rightBinding=pose.rightPalm;
    if(contactApplied){
        if(pose.contactKind==4){if(!PalmBinding(solved,33,rightBinding))return false;}
        else if(!PalmBinding(solved,7,leftBinding))return false;
    }
    leftPalm=Mul(Inverse(leftBinding),solved[7]);rightPalm=Mul(Inverse(rightBinding),solved[33]);
    wrists[0]=Position(solved[7]);wrists[1]=Position(solved[33]);
    chargingContact=contactApplied&&pose.contactKind==2;
    akSupport=pose.akFamily&&supporting&&!contactApplied;
    camera=pose.native[0];selectedWeapon=pose.weapon;return Rigid(camera)&&Rigid(leftPalm)&&Rigid(rightPalm);
}
void HandStatus(const char* why){if(lastHandStatus!=why){lastHandStatus=why;Log("HANDS %s",why);}}
bool Topology(void* rig){
    if(Value<int>(rig,0x14)!=70)return false;BYTE* meta=Value<BYTE*>(rig,8);if(!meta)return false;
    const int ids[]={0,1,2,3,4,5,6,7,28,29,30,31,32,33,54,69};const short parents[]={-1,-1,1,2,3,4,5,6,1,28,29,30,31,32,1,1};
    for(unsigned i=0;i<sizeof(ids)/sizeof(ids[0]);++i)if(Value<int>(meta,ids[i]*0x24)!=ids[i]||Value<short>(meta,ids[i]*0x24+6)!=parents[i])return false;
    for(int w:{7,33})for(int f=0;f<5;++f)for(int j=0;j<4;++j){const int bone=w+1+f*4+j;if(Value<int>(meta,bone*0x24)!=bone||Value<short>(meta,bone*0x24+6)!=(j?bone-1:w))return false;}
    return true;
}
bool PrepareDetailedBodyArms(void* source,Mat fitted[70],Mat*& originalBones){
    originalBones=nullptr;
    void* owner=Soldier();
    if(!owner||owner!=bodyOwner||Value<void*>(owner,0x38)!=source||
       Value<void*>(source)!=render+0x221410||Value<int>(source,0x3C)!=0||
       !LocalAlive()||Value<void*>(Value<void*>(Player(),0x80),4)!=owner||
       Value<int>(owner,0x2B8)!=0||!Config().hands||!referenceValid||!pairFrame.focused||
       (MenuActive()&&!RadioOverlayActive()))return false;
    FireFrame pose{};AcquireSRWLockShared(&fireLock);pose=fire;ReleaseSRWLockShared(&fireLock);
    const bool empty=InventoryStowed(owner);
    if(pose.owner!=owner||pose.identity!=Value<void*>(Player(),0xCC)||
       pose.rig!=Value<void*>(owner,0x288)||pose.emptyHands!=empty||
       (!empty&&(!pose.weapon||Value<int>(owner,0x1E0)!=pose.slot||Value<void*>(pose.weapon,0x28)!=owner))||
       pose.origin!=pairFrame.origin||pose.frame>pairFrame.id||pairFrame.id-pose.frame>2||
       GetTickCount64()-pose.tick>150||!Topology(pose.rig)||
       !pairFrame.hands[0].gripValid||!pairFrame.hands[1].gripValid)return false;
    Mat* bones=Value<Mat*>(source,0x174);
    if(!bones||bones!=Value<Mat*>(pose.rig,0x10)||Value<int>(source,0x178)!=70)return false;
    Mat sourceWorld{},tracked[70];
    if(!Copy(&sourceWorld,Value<Mat*>(source,0x5C),sizeof(sourceWorld))||!Rigid(sourceWorld)||
       !Copy(tracked,bones,sizeof(tracked)))return false;
    const Mat intoSource=Mul(bodyWorld,Inverse(sourceWorld));
    const Vec shoulders[]={Point(Position(bodyBones[15]),intoSource),Point(Position(bodyBones[31]),intoSource)};
    const float shoulderYaw=RoomShoulderOffset(pairFrame);
    Mat basis=sourceWorld;SetPosition(basis,{});
    const Mat turn=Mul(Mul(basis,Yaw(shoulderYaw)),Inverse(basis));
    if(!FitDetailedBodyArms(pose.native,tracked,intoSource,shoulders,fitted,turn))return false;
    originalBones=bones;
    static unsigned fits=0;
    if(++fits<=4||fits%7200==1)
        Log("FULLBODY167 detailed sleeves fitted to displayed shoulders eye=%d frame=%llu yaw=%.1f wrists/gun unchanged",activeEye,pairFrame.id,shoulderYaw*57.2957795f);
    return true;
}
bool RepairLaptopUnusedPose(void* weapon,void* rig,Mat pose[70]){
    // DZB2 UAV_PC stand/deploy/fire have an invalid mesh4 quaternion;
    // sprint/prone also leave later unused mesh tracks invalid. Both laptop
    // aliases use exactly three BundledMesh parts (bones 54..56). Only repair
    // unused mesh slots in this local pose copy, after all used bones passed
    // Rigid. Never relax validation of arms, camera or actual laptop parts.
    if(!PhysicalLaptop(weapon))return false;
    void* mesh=Value<void*>(weapon,0x38);int sub=0,parts=0;
    if(Value<void*>(mesh)!=render+0x21B350||
       !BundleLayout(Value<void*>(mesh,0x258),sub,parts)||parts!=3)return false;
    BYTE* meta=Value<BYTE*>(rig,8);if(!meta)return false;
    for(int i=57;i<70;++i)
        if(Value<int>(meta,i*0x24)!=i||Value<short>(meta,i*0x24+6)!=1)return false;
    unsigned repaired=0;
    for(int i=57;i<70;++i)if(!Rigid(pose[i])){pose[i]=pose[54];repaired|=1u<<(i-54);}
    static unsigned reports=0;
    if(repaired&&reports++<4)Log("LAPTOP103 unused mesh pose repaired mask=%04X parts=%d; arms and laptop parts validated",repaired,parts);
    return repaired!=0;
}
bool RepairProfileUnusedPose(void* weapon,void* rig,Mat pose[70]){
    // r106: only explicitly audited custom reload profiles can opt in. This
    // path runs after a bad pose is found; ordinary frames do no extra lookup.
    // A mesh-layout mismatch or any invalid USED bone still rejects the pose.
    char name[80]{};if(!ReloadName(weapon,name))return false;
    const auto* profile=FindReloadWeapon(name);
    if(!profile||!profile->nativeMeshParts)return false;
    void* mesh=Value<void*>(weapon,0x38);int sub=0,parts=0;
    if(Value<void*>(mesh)!=render+0x21B350||
       !BundleLayout(Value<void*>(mesh,0x258),sub,parts)||parts!=profile->nativeMeshParts)return false;
    const int first=54+parts;
    for(int i=0;i<first;++i)if(!Rigid(pose[i]))return false;
    BYTE* meta=Value<BYTE*>(rig,8);if(!meta)return false;
    for(int i=first;i<70;++i)
        if(Value<int>(meta,i*0x24)!=i||Value<short>(meta,i*0x24+6)!=1)return false;
    unsigned repaired=0;
    for(int i=first;i<70;++i)if(!Rigid(pose[i])){pose[i]=pose[54];repaired|=1u<<(i-54);}
    static unsigned reports=0;
    if(repaired&&reports++<12)Log("MRELOAD106 unused mesh pose repaired weapon=%s mask=%04X parts=%d; all used bones validated",name,repaired,parts);
    return repaired!=0;
}
bool RepairGadgetUnusedPose(void* weapon,void* rig,Mat pose[70]){
    char name[80]{};if(!ReloadName(weapon,name))return false;
    const int count=!strcmp(name,"yun_bf4defrib")?2:(!strcmp(name,"bf3_medikit")||!strcmp(name,"bf3_ammobox")||!strcmp(name,"javelin")||!strcmp(name,"javelin_v2"))?1:0;
    if(!count)return false;
    void* mesh=Value<void*>(weapon,0x38);int sub=0,parts=0;
    if(Value<void*>(mesh)!=render+0x21B350||!BundleLayout(Value<void*>(mesh,0x258),sub,parts)||parts!=count)return false;
    const int first=54+parts;
    for(int i=0;i<first;++i)if(!Rigid(pose[i]))return false;
    BYTE* meta=Value<BYTE*>(rig,8);if(!meta)return false;
    for(int i=first;i<70;++i)if(Value<int>(meta,i*0x24)!=i||Value<short>(meta,i*0x24+6)!=1)return false;
    bool repaired=false;
    for(int i=first;i<70;++i)if(!Rigid(pose[i])){pose[i]=pose[54];repaired=true;}
    return repaired;
}
// The audited Javelin has one mesh part and two SIDE handles (13mm fore/aft
// difference). Its legitimate left grip cannot pass a rifle foregrip z gate.
// Pin only this exact model's support socket to its native stand-animation pose.
void LauncherSideHandle(void* weapon){
    if(!binding.valid||!binding.rightReady)return;
    char name[80]{};if(!ReloadName(weapon,name)||
       (strcmp(name,"javelin")&&strcmp(name,"javelin_v2")))return;
    void* mesh=Value<void*>(weapon,0x38);int sub=0,parts=0;
    if(Value<void*>(mesh)!=render+0x21B350||!BundleLayout(Value<void*>(mesh,0x258),sub,parts)||parts!=1)return;
    const Mat left={{{0.33065648f,0.62066919f,-0.71094026f,0.00000000f},{0.54639879f,0.48831402f,0.68043941f,0.00000000f},{0.76948987f,-0.61344859f,-0.17766869f,0.00000000f},{-0.20462014f,-0.13358583f,0.30530634f,1.00000000f}}};
    binding.left=left;binding.leftReady=true;
}
void __cdecl ApplyHands(void* owner,void* weapon){
    if(!Config().hands){ClearVisualRecoil();return;}
    void* local=Soldier();
    if(!owner||owner!=local){static unsigned skipped=0;if(++skipped==1||skipped%18000==0)Log("HANDS waiting for local finalizer: calls=%u local=%p",skipped,local);return;} // before inspecting or writing any remote skeleton
    AcquireSRWLockExclusive(&fireLock);fire=FireFrame{};ReleaseSRWLockExclusive(&fireLock);
    Runtime::Frame sample{};if(!Runtime::Snapshot(sample)||!sample.focused||!referenceValid){ClearVisualRecoil();wasSupport=false;handAim={};HandStatus("waiting for a focused OpenXR frame");return;}
    DWORD process=0;GetWindowThreadProcessId(GetForegroundWindow(),&process);
    const bool menu=MenuActive(),radio=menu&&RadioOverlayActive();
    // The native radio is an interactive menu, but its stereo overlay still
    // needs tracked 1P bones and a fresh pose for the connected body arms.
    // This exception is visual only: LaunchHook keeps the full menu guard.
    if(process!=GetCurrentProcessId()||(menu&&!radio)){ClearVisualRecoil();wasSupport=false;handAim={};return;}
    if(Value<int>(owner,0x2B8)!=0||Value<void*>(owner,0x254)){ClearVisualRecoil();wasSupport=false;handAim={};HandStatus("native 1P mode inactive");return;}
    const bool empty=InventoryStowed(owner);
    void* rig=Value<void*>(owner,0x288);if((!weapon&&!empty)||!Topology(rig)){HandStatus("local rig/topology rejected");return;}
    // The selected inventory object comes from the verified caller; validate
    // its parent as well before publishing a gameplay firing pose.
    const bool weaponOwned=Value<void*>(weapon,0x28)==owner;
    Mat* output=Value<Mat*>(rig,0x10);Mat native[70],solved[70];if(!Copy(native,output,sizeof(native))){HandStatus("native pose unreadable");return;}
    for(int i=0;i<70;++i){
        // Empty wrists need the current camera/torso/arm pose, not an item
        // pose. Throw/equip animations can leave invalid weapon mesh tracks,
        // and Survival may remove the consumed laptop from the kit entirely.
        // Use valid dummy mesh transforms only in this solver copy. The native
        // item bones are not written below, and no firing pose is published.
        // Bone 1 and every arm/finger bone must still pass the original checks.
        if(empty&&i>=54)native[i]=native[1];
        if(Rigid(native[i]))continue;
        // The first invalid bone must be outside the laptop's used parts.
        // Repair also validates every remaining unused transform, so the
        // same complete valid pose reaches 1P, body-arm and launch solves.
        if(i>=55&&RepairGadgetUnusedPose(weapon,rig,native))break;
        if(i>=57&&RepairLaptopUnusedPose(weapon,rig,native))break;
        if(i>=57&&RepairProfileUnusedPose(weapon,rig,native))break;
        static unsigned rejected=0;if(rejected++<6)Log("HANDS invalid bone=%d pos=(%.4f %.4f %.4f) affine=(%.4f %.4f %.4f %.4f)",i,native[i].m[3][0],native[i].m[3][1],native[i].m[3][2],native[i].m[0][3],native[i].m[1][3],native[i].m[2][3],native[i].m[3][3]);HandStatus("native matrix rejected");return;
    }
    const auto& right=sample.hands[1];const auto& left=sample.hands[0];if(!right.gripValid||!right.aimValid){ClearVisualRecoil();wasSupport=false;handAim={};HandStatus("right aim/grip tracking unavailable");return;}
    if(handOrigin!=sample.origin||sample.time<handPoseTime||sample.time-handPoseTime>150000000){ClearVisualRecoil();wasSupport=false;handAim={};}
    handOrigin=sample.origin;handPoseTime=sample.time;
    const int slot=Value<int>(owner,0x1E0);
    void* passengerSeat=PassengerWeaponSeat(owner)?vehicleSample.seat:nullptr;
    const bool akFamily=ReloadBind(owner,weapon,rig,slot,sample);
    const bool defibrillator=IsDefibrillator(weapon);
    if(owner!=handOwner||rig!=handRig){palms=false;}
    if(owner!=handOwner||weapon!=handWeapon||rig!=handRig||slot!=handSlot||passengerSeat!=handPassengerSeat){
        // Refresh the native hand-to-gun binding on seat entry/exit even when
        // BF2 keeps the same rifle and rig. Do not carry the empty-hands or
        // previous seat's support/aim state into the newly visible weapon.
        handOwner=owner;handWeapon=weapon;handRig=rig;handSlot=slot;handPassengerSeat=passengerSeat;binding=HandBinding{};ClearVisualRecoil();wasSupport=false;handAim={};
        handWireLauncher=WireLauncherName(weapon);handStinger=StingerName(weapon);
        Log("HANDS ownership local=%p selected=%p slot=%d rig=%p bones=70 parent=%d",owner,weapon,slot,rig,weaponOwned?1:0);
        if(passengerSeat)Log("Passenger hands seat=%s empty=%d kitItemOwned=%d",vehicleSample.name,empty,weaponOwned);
    }
    const bool settled=binding.rightReady;if(!empty)binding.Update(native,GetTickCount64());
    if(!empty)LauncherSideHandle(weapon);
    if(empty||!palms||!settled){Mat rp{},lp{};if(PalmBinding(native,33,rp)&&PalmBinding(native,7,lp)){palmRight=rp;palmLeft=lp;palms=true;}}
    // Carry gadgets about the physical grip, with a fixed stock rest binding.
    // Mixing aim rotation and grip position made the medkit orbit the wrist.
    if(const auto* carry=empty?nullptr:PalmCarry(weapon)){
        palmRight=*carry->wristFromPalm;binding.right=*carry->wristFromItem;binding.rightReady=true;
    }else if(!empty&&c4Profile&&IsPhysicalC4(weapon)){
        const bool dz=Dzb2C4(weapon);
        palmRight=dz?dzC4ChargeWristFromPalm:c4ChargeWristFromPalm;
        binding.right=dz?dzC4ChargeWristFromItem:c4ChargeWristFromItem;binding.rightReady=true;
    }
    if(!empty)DefibHandBinding(weapon);
    SentryHandBinding(weapon);
    if(!settled&&binding.rightReady)Log("HANDS firing grip settled after equip animation");
    Mat body{};if(!Read(owner,0x88,body)||!Rigid(body)){HandStatus("local body transform rejected");return;}
    HandTargets target=Targets(native[0],body,sample,palmRight,palmLeft,palms,wasSupport,radio);
    if(!empty&&defibrillator&&Tuning().physicalDefib)ComfortablePaddles(target);
    Mat basis[70];if(empty)memcpy(basis,native,sizeof(basis));else ReloadHandBasis(native,basis);if(!empty)DefibHandBasis(weapon,basis);SentryHandBasis(weapon,basis);
    HandBinding solveBinding=binding;
    if(empty){
        // This binding exists only to solve free wrists. Never depend on the
        // consumed/hidden item's ownership, equip settling or grip offsets.
        solveBinding={};solveBinding.valid=true;
        solveBinding.right=Mul(basis[33],Inverse(basis[54]));
        solveBinding.left=Mul(basis[7],Inverse(basis[54]));
        target.freeHands=true;target.supportPressed=false;target.wasSupporting=false;
        target.pumpPose=false;target.pumpAimWeight=0;target.virtualStock=false;
    }
    if(!SolveHands(basis,solveBinding,target,solved,wasSupport,&handAim)){HandStatus("IK rejected an invalid or unreachable pose");return;}
    int contactKind=0;Mat contactLocal[21]{};
    if(!radio&&!target.freeHands)ApplyReload(sample,target,native,basis,solved,contactKind,contactLocal,wasSupport);
    if(!empty&&defibrillator&&Tuning().physicalDefib&&target.leftValid)solved[55]=Mul(DefibLeftContact(weapon),solved[7]);
    const Mat firingWeapon=solved[54]; // unchanged aiming result for LaunchHook
    auto kick=SampleVisualRecoil(sample,!empty&&!radio&&!target.freeHands&&!target.leftWeapon&&
        (!contactKind||(target.pumpPose&&contactKind==2))&&VisualRecoilReloadAllowed(owner,weapon));
    if(!ApplyVisualWeaponRecoil(target,wasSupport,kick.pitch,kick.yaw,kick.back,solved))kick={};
    if(!Copy(output+2,solved+2,(empty?52:68)*sizeof(Mat))){HandStatus("native pose write failed");return;}
    HandStatus(empty?"HANDS104 empty arms tracking; item pose excluded":"native arms and weapon pose applied");++handsApplied;
    if(handsApplied==1||handsApplied%1800==1)Log("HANDS applied=%u frame=%llu right=(%.3f %.3f %.3f) left=(%.3f %.3f %.3f) support=%d",handsApplied,sample.id,Position(target.rightGrip).x,Position(target.rightGrip).y,Position(target.rightGrip).z,Position(target.leftGrip).x,Position(target.leftGrip).y,Position(target.leftGrip).z,wasSupport?1:0);
    if(weaponOwned||empty){
        FireFrame next{};next.owner=owner;next.weapon=empty?nullptr:weapon;next.rig=rig;next.identity=Value<void*>(Player(),0xCC);next.emptyHands=empty;next.slot=slot;next.camera=Mul(native[0],body);next.trackingBase=Compose(HandPresentationBase(next.camera,sample),reference,Identity(),Config().units);next.nativeWeapon=Mul(native[54],body);next.trackedWeapon=Mul(firingWeapon,body);next.recoilPitch=kick.pitch;next.recoilYaw=kick.yaw;next.recoilBack=kick.back;next.frame=sample.id;next.origin=sample.origin;next.tick=GetTickCount64();
        memcpy(next.native,basis,sizeof(basis));next.gripBinding=solveBinding;next.rightPalm=palmRight;next.leftPalm=palmLeft;next.palmsValid=palms;next.supporting=wasSupport;next.aimState=handAim;
        next.weaponFromLeft=Mul(firingWeapon,Inverse(target.leftGrip));
        next.contactKind=contactKind;next.akFamily=!empty&&akFamily;next.defibrillator=!empty&&defibrillator;next.wireLauncher=!empty&&handWireLauncher;next.stinger=!empty&&handStinger;memcpy(next.leftContact,contactLocal,sizeof(contactLocal));
        AcquireSRWLockExclusive(&fireLock);fire=next;ReleaseSRWLockExclusive(&fireLock);
    }
}
__declspec(naked) void FinalizeHook(){__asm{
    push ebp
    mov ebp,esp
    push ebx
    push ecx
    push dword ptr [ebp+8]
    call dword ptr [originalFinalize]
    push dword ptr [ebp-4]
    push dword ptr [ebp-8]
    call ApplyHands
    add esp,8
    pop ecx
    pop ebx
    pop ebp
    ret 4
}}
using Launch=const Mat*(__thiscall*)(void*);Launch originalLaunch=nullptr;
thread_local Mat launchResult{};
const Mat* __fastcall LaunchHook(void* self,void*){
    const Mat* native=originalLaunch(self);if(!self)return native;
    const void* launchedWeapon=Value<void*>(static_cast<BYTE*>(self)-4);
    AcquireSRWLockShared(&fireLock);
    // This hook also receives other soldiers' weapons. Reject those before
    // copying the entire bone/contact snapshot or looking up the local player.
    if(!fire.weapon||launchedWeapon!=fire.weapon){ReleaseSRWLockShared(&fireLock);return native;}
    FireFrame pose=fire;ReleaseSRWLockShared(&fireLock);
    if(!self||!pose.weapon||pose.owner!=Soldier()||Value<int>(pose.owner,0x1E0)!=pose.slot||Value<void*>(static_cast<BYTE*>(self)-4)!=pose.weapon||Value<void*>(pose.weapon,0x28)!=pose.owner||GetTickCount64()-pose.tick>150||MenuActive())return native;
    void* table=Value<void*>(self);if(table!=game+0x4F4FB0&&table!=game+0x4F77A0&&table!=game+0x4F7EE0&&table!=game+0x4FA8F8)return native;
    DWORD process=0;GetWindowThreadProcessId(GetForegroundWindow(),&process);
    Runtime::Frame f{};if(process!=GetCurrentProcessId()||!Runtime::Snapshot(f)||!f.focused||!f.hands[1].aimValid||!f.hands[1].gripValid||f.origin!=pose.origin||f.id<pose.frame||f.id-pose.frame>1||!LocalAlive()||Value<int>(pose.owner,0x2B8)!=0||Value<void*>(pose.owner,0x254)||Value<void*>(pose.owner,0x288)!=pose.rig)return native;
    if(pose.defibrillator&&Tuning().physicalDefib&&DefibLaunch(pose,f,launchResult)){
        launchResult=LocalToyFrame().Camera(launchResult);return &launchResult;
    }
    // Input can fire before the next native animation callback. Recompute
    // from this frame's already-located sample using the last verified local
    // rig/binding; do not locate a second, different OpenXR pose here.
    if(f.id!=pose.frame){
        Mat solved[70],body{};bool support=false;
        if(!Read(pose.owner,0x88,body)||!Rigid(body))return native;
        HandTargets target=Targets(pose.native[0],body,f,pose.rightPalm,pose.leftPalm,pose.palmsValid,pose.supporting);
        if(pose.defibrillator&&Tuning().physicalDefib)ComfortablePaddles(target);
        if(!SolveHands(pose.native,pose.gripBinding,target,solved,support,&pose.aimState))return native;
        pose.camera=Mul(pose.native[0],body);pose.trackingBase=Compose(HandPresentationBase(pose.camera,f),reference,Identity(),Config().units);pose.trackedWeapon=Mul(solved[54],body);pose.frame=f.id;
    }
    // +228 sources the already-bound equipped object. Map relative to that
    // object, not the camera: this avoids applying the tracked turn twice.
    if(Value<BYTE>(pose.weapon,0x228)){
        Mat source{},bound{};if(!Read(native,0,source)||!Read(pose.weapon,0x88,bound)||!MapLaunch(source,pose.camera,bound,pose.trackedWeapon,true,launchResult))return native;
        launchResult=LocalToyFrame().Camera(launchResult);
        return &launchResult;
    }
    Mat source{};if(!Read(native,0,source)||!MapLaunch(source,pose.camera,pose.nativeWeapon,pose.trackedWeapon,false,launchResult))return native;
    launchResult=LocalToyFrame().Camera(launchResult);
    static unsigned n=0;if(++n<=8)Log("FIRE owned LaunchMatrix follows tracked gun; frame=%llu",pose.frame);return &launchResult;
}
bool InstallHands(){
    const BYTE call[]={0xE8,0x9A,0xE0,0xFF,0xFF};const BYTE finalize[]={0x55,0x8B,0xEC,0x81,0xEC,0xC4,0,0,0,0x57,0x8B,0xF9};
    const BYTE bindingCall[]={0x8B,0x13,0x50,0x8B,0xCB,0xFF,0x92,0xE8,0,0,0};
    if(!Match(game+0x21F801,call,5)||!Match(game+0x21D8A0,finalize,sizeof(finalize))||!Match(game+0x21F866,bindingCall,sizeof(bindingCall)))return false;
    DWORD old;if(!VirtualProtect(game+0x21F801,5,PAGE_EXECUTE_READWRITE,&old))return false;originalFinalize=reinterpret_cast<Finalizer>(game+0x21D8A0);
    *reinterpret_cast<LONG*>(game+0x21F802)=(LONG)(reinterpret_cast<BYTE*>(&FinalizeHook)-(game+0x21F806));DWORD ignored;VirtualProtect(game+0x21F801,5,old,&ignored);FlushInstructionCache(GetCurrentProcess(),game+0x21F801,5);
    const BYTE launch[]={0x55,0x8B,0xEC,0x83,0xEC,0x10};const bool fireHook=Jump(game+0x220950,launch,sizeof(launch),reinterpret_cast<void*>(&LaunchHook),reinterpret_cast<void**>(&originalLaunch));
    Log("HANDS native local-owner hook installed at BF2+21F801; owned launch adapter=%d",fireHook?1:0);
    Log("RADIO101 tracked 1P/body arms enabled for shoulder-radio overlay; support/contact suspended; native menu fire guard retained");return true;
}
}
int CurrentOpticReceiver(){return InventoryStowed(Soldier())?0:HeldOpticHost();}
int DrawPrimaryForOptics(){
    void *owner=nullptr,*life=nullptr;
    if(!FootOwner(owner,life)||InventoryThrowBusy()||!LocalAlive())return 0;
    constexpr int primary=3;
    void* item=InventoryItem(owner,primary);
    char name[80]{};
    if(!item||!ReloadName(item,name)||InventoryItemAway(primary,GetTickCount64()))return 0;
    const int host=WeaponOptics::Find(name);
    if(!WeaponOptics::Installed().Receiver(host))return 0;
    if(Value<int>(owner,0x1E0)!=primary)return 2;
    if(Value<void*>(item,0x28)!=owner)return 2;
    if(inventoryHands.owner==owner&&inventoryHands.identity==life){
        inventoryHands.empty=false;
        inventoryHands.selected=primary;
        inventoryHands.releaseArmed=false;
    }
    return 1;
}
void ResetBodyResources(){ReleaseCabinMeshes();ReleaseOpticGPU();bodyReady=bodyDepthShared=false;ReleaseBodyDepth();ReleaseBodyMasks();}
bool Install(){
    if(attempted)return installed;attempted=true;game=reinterpret_cast<BYTE*>(GetModuleHandleA(nullptr));render=reinterpret_cast<BYTE*>(GetModuleHandleA("RendDX9.dll"));if(!game||!render)return false;
    Log("BUILD r194 Time of Day test: native lighting, optional SF skies and mod-aware visibility; corrected live mounted-sight material layout; per-eye surround confirmation; r193 original red-dot improvement retained; DZB2 tank/APC exterior views excluded");
    // Renderer slot 10, after BF2+533AB installs this frame's player camera.
    // Slot 11 (+2C2E0) has a different ABI and is NOT the frame entry point.
    const BYTE scene[]={0x55,0x8B,0xEC,0x83,0xE4,0xF8};
    const BYTE present[]={0x55,0x8B,0xEC,0x81,0xEC,0xF8,0,0,0};
    const BYTE presentGate[]={0x80,0xBB,1,1,0,0,0,0x74,9};
    const BYTE skipPresent[]={0x8B,0x45,8,0x83,0xF8,3,0x75,0x0F,0xB0,1,0x88,0x83,1,1,0,0,0x5B,0x8B,0xE5,0x5D,0xC2,4,0};
    const BYTE endFlags[]={0xC6,0x86,1,1,0,0,0,0xC6,0x86,0,1,0,0,0};
    const BYTE swapPresent[]={0x52,0x6A,0,0x6A,0,0x6A,0,0x6A,0,0x50,0xFF,0x51,0x0C};
    const BYTE projection[]={0x55,0x8B,0xEC,0x51,0x56,0x8B,0xF1};const BYTE setter[]={0x55,0x8B,0xEC,0x8B,0x45,0x08};
    const BYTE projProfile[]={0xB8,1,0,0,0,0x84,0x86,0x28,4,0,0};const BYTE camProfile[]={0x50,0x8D,0x4E,0x3C};
    if(!Match(render+0x300C0,scene,sizeof(scene))||Value<void*>(render,0x1E0468+10*4)!=render+0x300C0||Value<void*>(render,0x1E0468+18*4)!=render+0xC9C0||Value<void*>(render,0x1E0468+53*4)!=render+0xC9D0||!Match(render+0x1C2FA7,projProfile,sizeof(projProfile))||!Match(render+0x1C3129,camProfile,sizeof(camProfile))){Log("Unsupported BF2/RendDX9 native profile; keeping desktop rendering");return false;}
    if(!Match(render+0x5A50,present,sizeof(present))||!Match(render+0x5A5C,presentGate,sizeof(presentGate))||!Match(render+0x5A6E,skipPresent,sizeof(skipPresent))||!Match(render+0x566A,endFlags,sizeof(endFlags))||!Match(render+0x5AAC,swapPresent,sizeof(swapPresent))||!Match(render+0x5B9D,swapPresent,sizeof(swapPresent))||Value<void*>(render,0x1E0468+52*4)!=render+0x5A50){Log("Native swap-chain Present profile rejected; stereo replay omitted");return false;}
    if(!Jump(render+0x5A50,present,sizeof(present),reinterpret_cast<void*>(&PresentHook),reinterpret_cast<void**>(&originalPresent)))return false;
    if(!Jump(render+0x1C3120,setter,sizeof(setter),reinterpret_cast<void*>(&SetCamera),reinterpret_cast<void**>(&originalSetter)))return false;
    if(!Jump(render+0x1C2FA0,projection,sizeof(projection),reinterpret_cast<void*>(&BuildProjection),reinterpret_cast<void**>(&originalProjection)))return false;
    if(!Jump(render+0x300C0,scene,sizeof(scene),reinterpret_cast<void*>(&SceneHook),reinterpret_cast<void**>(&originalScene)))return false;
    InstallModelDetailProfile();
    InstallViewDistanceProfile();
    Log("NV164 per-view native night-vision glow history profile=%d",InstallNightVisionHistory());
    if(!InstallHud())Log("HUD deployment pointer profile rejected");
    if(!InstallHudDraw())Log("HUD draw profile rejected; keeping native canvas");
    Log("HUD53 defibrillator picture profile=%d",InstallDefibHud());
    if(Config().hands&&!InstallHands())Log("HANDS profile rejected; native hands disabled");
    if(Config().hands&&!InstallScopeAds())Log("ADS149 native zoom profile rejected; automatic ADS disabled");
    Log("GUIDANCE96 local SRAW/ERYX native wire-update profile=%d",Config().hands&&InstallLauncherGuidance());
    Log("STINGER116 native heat-seeker controller profile=%d",Config().hands&&InstallStingerGuidance());
    reloadProfile=InstallReload();reloadSoundProfile=InstallReloadSound();
    Log("MRELOAD21 native ammo gate=%d enabled=%d chargingMode=%d sounds=%d profiles=%u; left trigger grab; B reload only with manual mode off",reloadProfile?1:0,Tuning().manualReload?1:0,Config().chargingHandle,reloadSoundProfile?1:0,static_cast<unsigned>(sizeof(reloadWeapons)/sizeof(reloadWeapons[0])));
    vehicleProfile=InstallVehicle();Log("VEHICLE r7 native occupied-seat profile=%d; stock pilot/turret roles enabled",vehicleProfile?1:0);
    wreckProfile=InstallWreckView();Log("HELMET63 vehicle/debris weak reference profile=%d",wreckProfile?1:0);
    locomotionProfile=InstallLocomotion();Log("MOVE47 native infantry input profile=%d; HMD walking/sprint, exact snap, roomscale follow",locomotionProfile?1:0);
    if(!InstallLadderLook())Log("LADDER97 profile unavailable; native ladder checks retained");
    bodyProfile=InstallFullBody();Log("FULLBODY2 native mesh submission profile=%d",bodyProfile?1:0);
    vehicleAttachmentProfile=InstallVehicleAttachment();Log("SEATED173 native local attachment profile=%d",vehicleAttachmentProfile?1:0);
    drivingProfile=bodyProfile&&vehicleAttachmentProfile&&InstallDriving();Log("DRIVE173 optional native wheel/IK profile=%d",drivingProfile?1:0);
    inventoryWorldProfile=InstallInventoryWorld();physicalThrowProfile=InstallPhysicalThrow();
    InstallCombatFeedback();
    InstallVisualRecoil();
    InstallShellCamera();
    c4Profile=InstallPhysicalC4();Log("C454 split controller native profile=%d",c4Profile);
    Log("GEAR51 world=%d nativeThrow=%d",inventoryWorldProfile,physicalThrowProfile);
    Log("TOY5 player name tags profile=%d",InstallToyTags()?1:0);
    Log("TOY5 dynamic shadows profile=%d",InstallToyShadows()?1:0);
    Log("TOY infantry vs vehicle contact profile=%d",InstallToyVehicleCollision()?1:0);
    gearProfile=InstallInventoryGear();Log("GEAR51 native inventory mesh profile=%d",gearProfile?1:0);
    Log("Road seats: native driver kit profile=%d",gearProfile&&InstallRoadSeats());
    bodyDepthProfile=bodyProfile&&InstallBodyDepth();Log("FULLBODY7 weapon depth boundary profile=%d",bodyDepthProfile?1:0);
    installed=true;Log("PROFILE r3: RendDX9+300C0 frame entry and +5A50 native swap-chain Present connected");return true;
}
bool FlushDeferredPresent(){
    if(!deferredRenderer||!originalPresent)return false;
    void* renderer=deferredRenderer;const unsigned mode=deferredPresentMode;deferredRenderer=nullptr;
    // The skip-mode call marked this renderer presented. Re-open exactly that
    // boundary, then let the native path present its selected chain and handle
    // device loss/errors. Do not substitute a Device::Present on another chain.
    const BYTE pending=0;if(!Copy(static_cast<BYTE*>(renderer)+0x101,&pending,1)){Log("PRESENT could not reopen deferred native boundary");return true;}
    if(!originalPresent(renderer,mode)){static unsigned failed=0;if(++failed<=8)Log("PRESENT native deferred present failed #%u",failed);}return true;
}
bool FrontendActive(){if(!game)return false;void* menu=Value<void*>(game,0x587358);const auto table=Value<void*>(menu);return menu&&(table==game+0x4A29E8||table==game+0x4A2AF8)&&Value<BYTE>(menu,8)==1;}
bool MenuActive(){
    const bool frontend=FrontendActive(),deployment=DeploymentActive();
    if(game){
        void* hud=Class("HudManager");const int mode=Value<void*>(hud)==game+0x526130?Value<int>(hud,0x250):-1;
        static int prior=-2;static ULONGLONG last=0;
        if(mode!=prior&&GetTickCount64()-last>500){
            prior=mode;last=GetTickCount64();void* root=Value<void*>(hud,0xF4);void* pointer=Value<void*>(root,0x20);
            Log("HUD mode=%d enabled=%u frontend=%d deployment=%d root=%p table=%p pointer=%p table=%p",mode,(unsigned)Value<BYTE>(hud,0x248),frontend?1:0,deployment?1:0,root,Value<void*>(root),pointer,Value<void*>(pointer));
        }
    }return frontend||deployment;
}
bool DeploymentActive(){HudTarget target;return Hud(target);}
int StingerSoundState(){
    AcquireSRWLockShared(&seekerLock);const auto view=seekerView;ReleaseSRWLockShared(&seekerLock);
    const auto now=GetTickCount64();
    if(!view.weapon||!view.tracking||now<view.tick||now-view.tick>150)return 0;
    AcquireSRWLockShared(&fireLock);
    const bool equipped=fire.stinger&&fire.weapon==view.weapon&&now>=fire.tick&&now-fire.tick<=150;
    void* owner=fire.owner;const int slot=fire.slot;
    ReleaseSRWLockShared(&fireLock);
    if(!equipped||owner!=Soldier()||!LocalAlive()||MenuActive()||InventoryStowed(owner)||Value<int>(owner,0x1E0)!=slot)return 0;
    return view.locked?2:1;
}
bool RadioMenuActive(){HudTarget target;return Hud(target)&&NativeRadioVisible();}
bool RadioOverlayActive(){
    // Keep input/gameplay menu guards intact. Only presentation is exempted,
    // for a visible native infantry OR vehicle radio and a recent physical
    // request. Named native visibility is authoritative across seat HUD modes.
    AcquireSRWLockShared(&pointerLock);const auto tick=radioOverlayTick;ReleaseSRWLockShared(&pointerLock);
    const auto now=GetTickCount64();
    if(!tick||now<tick||now-tick>250||!LocalAlive()||FrontendActive())return false;
    void* hud=Class("HudManager");
    if(Value<void*>(hud)!=game+0x526130)return false;
    return RadioMenuActive();
}
bool FlatMenuActive(){return MenuActive()&&!RadioOverlayActive();}
void PublishRadioPointer(float u,float v,bool pressed,std::uint64_t serial){
    const bool valid=std::isfinite(u+v)&&u>=0&&u<=1&&v>=0&&v<=1;
    AcquireSRWLockExclusive(&pointerLock);
    pointerRequest={valid,valid&&pressed,u,v,GetTickCount64(),serial,true};
    if(valid)radioOverlayTick=pointerRequest.tick;
    if(!pressed)radioPointerConsumed=0;
    ReleaseSRWLockExclusive(&pointerLock);
}
bool RadioPointerConsumed(std::uint64_t serial){
    AcquireSRWLockShared(&pointerLock);const bool consumed=serial&&radioPointerConsumed==serial;ReleaseSRWLockShared(&pointerLock);return consumed;
}
void PublishPointer(bool valid,float u,float v,bool pressed,std::uint64_t serial){
    valid=valid&&std::isfinite(u+v)&&u>=0&&u<=1&&v>=0&&v<=1;
    AcquireSRWLockExclusive(&pointerLock);pointerRequest={valid,valid&&pressed,u,v,GetTickCount64(),serial};ReleaseSRWLockExclusive(&pointerLock);
}
bool LocalAlive(){void* player=Player();return player&&Soldier()&&!Value<BYTE>(player,0xE8);}
bool ImmersiveDrivingControls(const Runtime::Frame& f,bool actions,bool horn,bool& nativeForward,bool& nativeHorn){return UpdateDriving(f,actions,horn,nativeForward,nativeHorn);}
bool ImmersiveDrivingGripInput(const Runtime::Frame& f){return DrivingGripInput(f);}
bool DrivingHandOnWheel(int hand){
    AcquireSRWLockShared(&drivingLock);
    const bool held=driving.enabled&&driving.seat==vehicleSample.seat&&driving.control.hands[hand].held;
    ReleaseSRWLockShared(&drivingLock);return held;
}
void ClearImmersiveDriving(){ClearDriving();}
bool TankShellCameraActive(){return ShellPublished();}
void CancelTankShellCamera(){StopSniperSlowMotion();shellCancelled.store(true);shellPublished.store(0);ShellWind::Stop();}
void ClearCombatHaptics(){ClearCombat();CancelTankShellCamera();}
void UpdateCombatHaptics(const Runtime::Frame& f){UpdateCombat(f);}
bool VehicleCameraView(VehicleCameras::View& view){
    if(!LiveCamera(cameraView))return false;
    view=cameraView;return true;
}
bool PreviewVehicleCamera(const VehicleCameras::View& view){
    if(!LiveCamera(view))return false;
    cameraView.placement=view.placement;return true;
}
bool SaveVehicleCamera(const VehicleCameras::View& view,bool reset){
    if(!LiveCamera(view))return false;
    auto p=reset?VehicleCameras::Placement{}:view.placement;
    char data[192];sprintf_s(data,"%d %d %.6f %.6f %.6f %.4f %.4f %.4f",p.enabled,p.level,
            p.value[0],p.value[1],p.value[2],p.value[3],p.value[4],p.value[5]);
    if(!WritePrivateProfileStringA(cameraSection.c_str(),cameraKey.c_str(),reset?nullptr:data,cameraFile.c_str()))return false;
    savedCamera=p;cameraView.placement=p;return true;
}
void CancelVehicleCameraPreview(){cameraView.placement=savedCamera;}
bool CameraReady(){
    if(!installed||!ResolveViews())return false;
    const bool alive=LocalAlive();const auto now=GetTickCount64();
    const bool liveKit=alive&&DeploymentActive()&&!NativeRadioVisible();
    Runtime::Frame f{};Mat native{};
    if(Runtime::Snapshot(f)&&Read(views[0].object,0x3C,native))UpdateHelmetView(f,native,liveKit);
    // The native Suicide button only commits death; it leaves the kit canvas
    // open. Use its native Done/Spawn action once the helmet view is ready.
    // Minimize also clears SetSpawnPoint, cancelling the selected respawn;
    // preserving that flag lets BF2 spawn normally when the countdown ends.
    // Opening the kit again while dead remains available for respawning.
    static bool aliveBefore=false;
    static ULONGLONG pendingDeath=0,liveKitTick=0;static void* deathPlayer=nullptr;static void* kitPlayer=nullptr;
    if(liveKit){liveKitTick=now;kitPlayer=Player();}
    // The Suicide callback may close the canvas one update before the dead
    // flag arrives. Remember this player's recent live kit interaction.
    if(aliveBefore&&!alive&&kitPlayer==Player()&&liveKitTick&&now>=liveKitTick&&now-liveKitTick<1200){pendingDeath=now;deathPlayer=Player();}
    if(alive||FrontendActive()||Player()!=deathPlayer||(pendingDeath&&now-pendingDeath>1200))pendingDeath=0;
    if(pendingDeath&&helmet.active&&DeploymentActive()&&DICE::detail::g_pMainConsole){
        pendingDeath=0;
        DICE::invoke("hudManager.setDone 1");
        Log("HELMET121 kit-menu death: native Done requested once; selected respawn retained for countdown");
    }
    aliveBefore=alive;
    return alive||helmet.active;
}
int BodySlotControls(const Runtime::Frame& f,bool enabled,bool actions,bool grip,int cycle,bool& consume){
    if(UpdateSurvivalSentryGrip(f,enabled&&actions&&!CurrentRoadSeat(Soldier()),grip)){consume=true;return -1;}
    const int draw=UpdateBodySlots(f,enabled,actions,grip,cycle,consume);UpdateRightCooking(f);return draw;
}
int FireModeItem(){
    void* owner=nullptr;void* identity=nullptr;
    if(!FootOwner(owner,identity)||InventoryStowed(owner)||inventoryHands.pending||InventoryThrowBusy())return 0;
    const int item=Value<int>(owner,0x1E0);void* weapon=InventoryItem(owner,item);
    // Reselecting the equipped number lets BF2 apply its own fire-mode rules.
    // F is c_PIToggleWeapon (next weapon), not an infantry fire-mode input.
    return weapon&&Value<void*>(weapon,0x28)==owner?item:0;
}
bool GrenadePrimed(){const auto t=ThrowSnapshot();return RightGrenadePrimed()||(t.active&&t.cookStart>=0&&ThrowOwned(t));}
void ClearBodySlotControls(){
#ifdef BF2VR_ROAD_SEAT_QA
    // The headless client has no focused XR session. While the regression
    // supplies focused tracking frames it owns the input normally supplied by XR.
    if(roadQaSimulatingGrip.load())return;
#endif
    ResetBodySlots();
}
bool PreviewBodySlotLayout(const Runtime::Frame& f,const float offsets[7][3],const float rotations[7][3],float height,int selected,bool pistolChest,Mat& torso){return UpdateSlotPreview(f,offsets,rotations,height,selected,pistolChest,torso);}
void ClearBodySlotLayoutPreview(){EndSlotPreview();}
bool EmptyHands(){return InventoryStowed(Soldier());}
void RoadWeaponTrigger(bool eligible,bool firing){
    void* owner=eligible?Soldier():nullptr;
    void* seat=owner?CurrentRoadSeat(owner):nullptr;
    roadFiringSeat.store(seat&&firing&&!InventoryStowed(owner)?seat:nullptr);
    roadInputSeat.store(seat);
    roadInputTick.store(GetTickCount64());
    roadInputOwner.store(seat?owner:nullptr);
}
bool NightVisionAvailable(){
    // Checked only on a fresh helmet-trigger gesture, not a per-frame scan.
    // XPack nightvisiongoggles declares isNightVision=1 and itemIndex=7.
    // Other mods can use slot 7 for an ordinary weapon: never select that
    // item just because the controller happened to be above the forehead.
    char name[80]{};void* goggles=InventoryItem(Soldier(),7);
    return LocalAlive()&&goggles&&ReloadName(goggles,name)&&!std::strcmp(name,"nightvisiongoggles");
}
bool C4Controls(const Runtime::Frame& f,bool enabled,bool left,bool right,bool& down){return UpdateC4(f,enabled,left,right,down);}
void ClearC4Controls(){SuspendC4();}
bool PhysicalItemFire(const Runtime::Frame& f,bool& down){return InventoryFireControls(f,down);}
bool DefibControls(const Runtime::Frame& f,bool enabled,bool& firing){return UpdateDefib(f,enabled,firing);}
bool KnifeControls(const Runtime::Frame& f,bool enabled,bool& firing){return UpdateKnife(f,enabled,firing);}
void ClearDefibControls(){ResetDefib();ResetKnife();}
void Recenter(const Runtime::Frame& frame){if(!frame.valid)return;CancelTankShellCamera();ClearFootCommand();++referenceGeneration;CancelManualReload();ResetBodySlots();ResetDefib();ResetKnife();ResetC4();if(helmet.active){helmet.tracking=frame.head;helmet.origin=frame.origin;}handAim={};wasSupport=false;handPoseTime=0;reference=Level(frame.head);referenceValid=true;vehicleSample={};vehicleTick=0;vehicleViewValid=false;Log("TRACKING shared head/eye/hand reference reset frame=%llu",frame.id);}
Mat Reference(){return reference;}
void StopLocomotion(){ResetScopeAds();ClearFootCommand();}
bool FootLocomotion(const Runtime::Frame& f,Vec stick,float snap,float smoothRate,bool enabled){
    void* owner=nullptr;void* identity=nullptr;
    if(!locomotionProfile||!enabled||!f.valid||!f.focused||!FootOwner(owner,identity)||!Rigid(f.head)||!std::isfinite(stick.x+stick.z+snap+smoothRate)){
        ClearFootCommand();return false;
    }
    const auto tune=Tuning();
    AcquireSRWLockExclusive(&footLock);
    // Keep an unconsumed one-shot through render frames with no simulation tick.
    if(footCommand.soldier==owner&&footCommand.identity==identity&&footCommand.origin==f.origin&&f.tick>=footCommand.tick&&f.tick-footCommand.tick<150)
        snap=std::max(-1.570796327f,std::min(1.570796327f,snap+footCommand.snap));
    footCommand={owner,identity,f.head,stick,tune.hmdMovement,tune.roomscale,tune.roomscaleRadius,snap,std::max(-1500.f,std::min(1500.f,smoothRate)),f.id,f.origin,f.tick};
    footCommand.wingsuit=tune.wingsuit;
    footCommand.wingPose=UpdateWingGesture(f,tune.wingsuit);
    AdvanceFootPresentation(f,owner,identity,tune.smoothTurn&&!tune.snapTurn,smoothRate);
    ReleaseSRWLockExclusive(&footLock);InterlockedExchangePointer(&footOwnerPublished,owner);return true;
}
bool SniperScopeZoomControls(const Runtime::Frame& f,bool enabled){return UpdateSniperScopeZoom(f,enabled);}
void ResetSniperScopeZoomInput(){scopeZoomInput={};}
void CancelManualReload(){
    AcquireSRWLockExclusive(&reloadLock);reloadInput.enabled=false;
    reloadWeaponPublished.store(nullptr,std::memory_order_release);
    ReloadAudio::Stop();reload.soundSuppressed=false;
    if(ReloadActive())ReloadCancel("gameplay ended or recentered",GetTickCount64());
    reload.request=false;reload.feedback=0;reload.feedbackMs=0;ResetLmgReload();
    // A respawn can reuse soldier/weapon addresses while replacing components.
    // Reacquire the ammo interface and idle socket after gameplay resumes.
    reload.buttonReload=reload.buttonReloadSeen=false;reload.buttonIdleTick=0;
    reload.ammo={};reload.restValid=false;reload.handRestValid=false;reload.visualKind=0;reload.poseTick=0;
    reload.magazineLatch=0;reload.magazineLatchTick=0;
    reload.shellPermit=false;reload.actionPending=false;reload.actionPoseUntil=0;reload.pumpContact=false;
    reload.pumpAimValid=false;reload.pumpAimReturnTick=0;
    for(auto& m:reloadActionMemory)m={};
    ReleaseSRWLockExclusive(&reloadLock);
}
ManualReloadInput ManualReloadControls(const Runtime::Frame& f,bool enabled,bool grab,bool fallback,bool eject,bool rightGrab){
    ManualReloadInput result{};AcquireSRWLockExclusive(&reloadLock);
    const auto now=GetTickCount64();
    static bool ejectWas=false;
    const bool ejectEdge=eject&&!ejectWas;ejectWas=eject;
    const bool wasFallback=reloadInput.bypass;
    if(f.hands[1].trigger<.40f){reload.rightFireRelease=false;if(reload.leftCarry)reload.rightBoltArmed=true;}
    if(reload.leftCarry)grab=reload.rightBoltArmed&&rightGrab;
    const bool keptGrip=reloadInput.enabled&&reloadInput.supportGrip&&reloadInput.origin==f.origin&&now>=reloadInput.tick&&now-reloadInput.tick<150;
    const bool grip=f.hands[0].squeeze>(keptGrip?.35f:.65f);
    reloadInput={enabled&&Tuning().manualReload&&f.focused&&f.hands[0].gripValid&&f.hands[0].aimValid&&f.hands[1].gripValid&&f.hands[1].aimValid,grab,fallback,grip,f.origin,f.id,now};
    if(!reloadInput.enabled||fallback){
        if(fallback&&!wasFallback){
            ReloadCancel("B button reload",now);
            reload.buttonReload=true;reload.buttonReloadSeen=reload.ammo.state>=2;
            reload.buttonReloadTick=now;reload.buttonIdleTick=0;
            if(reload.profile)Log("MRELOAD35 button reload started weapon=%s nativeState=%d rounds=%d",reload.profile->name,reload.ammo.state,reload.ammo.rounds);
        }else if(!fallback&&(ReloadActive()||reload.actionPending))ReloadCancel("controls/tracking unavailable",now);
        if(fallback){reload.bypassUntil=now+(reload.profile&&reload.profile->reloadAmount?15000:7000);reload.buttonReloadTick=now;}
        reload.lastGrab=grab;
    }
    if(reloadInput.enabled&&!fallback){
        if(ejectEdge&&ManualMagazineButton()&&ReloadOwned(now))reload.ejectPending=true;
        result.reloadPulse=reload.request&&ReloadOwned(now);reload.request=false;
        result.blockFire=ReloadBlocksFire()&&ReloadOwned(now);
        result.haptic=reload.feedback;result.hapticMs=reload.feedbackMs;result.hapticHand=reload.handleRight?1:0;
    }
    // Event-only feedback for the reported post-reload fire/support lock.
    // No per-frame diagnostic sampling or additional native fire queries.
    static bool fireWas=false,supportWas=false;
    const bool fireDown=f.hands[1].trigger>.55f,supportDown=reloadInput.supportGrip;
    if(reloadInput.enabled&&reload.supported&&((fireDown&&!fireWas)||(supportDown&&!supportWas)))
        Log("MRELOAD31 input weapon=%s fire=%d support=%d grab=%d phase=%s blockFire=%d pending=%d nativeState=%d rounds=%d",reload.profile->name,
            fireDown?1:0,supportDown?1:0,grab?1:0,ReloadPhaseName(),result.blockFire?1:0,reload.actionPending?1:0,reload.ammo.state,reload.ammo.rounds);
    fireWas=fireDown;supportWas=supportDown;
    reload.feedback=0;reload.feedbackMs=0;ReleaseSRWLockExclusive(&reloadLock);return result;
}
VehicleInput Vehicle(const Runtime::Frame& f,float yawStep,float pitchStep){
    VehicleInput out;VehicleSample s;if(!ReadVehicle(s))return out;
    out.role=s.role;out.seat=reinterpret_cast<std::uintptr_t>(s.seat);out.personalWeapon=s.personalWeapon;out.roadWeapon=s.roadWeapon;
    // Looking around the shell must never become head-aim feedback to the tank.
    if(ShellPublished())return out;
    if(!f.valid||!f.focused||!vehicleViewValid||!SameVehicle(s,vehicleSample)||s.role!=vehicleSample.role||s.remoteCamera!=vehicleSample.remoteCamera||!vehicleTick||GetTickCount64()-vehicleTick>150)return out;
    // Wait for the render path to reacquire this mode's camera center before
    // emitting head feedback. A menu edit can precede the next stereo pair.
    if(AimedSeat(s.role)&&Tuning().headAim!=vehicleHeadAim)return out;
    if(s.freeLook){
        // Camera-only look: no native mouse event, steering, gun traverse or
        // infantry heading change. HMD tracking remains relative to the seat.
        out.lookValid=true;
        if(std::isfinite(yawStep+pitchStep)){
            vehicleLookYaw=std::remainder(vehicleLookYaw+std::fmax(-.175f,std::fmin(.175f,yawStep)),6.283185307f);
            vehicleLookPitch=std::fmax(-1.3962634f,std::fmin(1.3962634f,vehicleLookPitch+std::fmax(-.175f,std::fmin(.175f,pitchStep))));
            vehicleBase=VehicleLookBase(Mul(vehicleLocal,vehicleSample.world));
        }
        return out;
    }
    if(!AimedSeat(s.role)||!Tuning().headAim)return out;
    // Stick motion changes the common aiming/view center. Adding raw mouse
    // counts to head feedback would make that feedback undo the stick input.
    if(std::isfinite(yawStep+pitchStep)){
        if(s.role==VehicleRole::Aimed)vehicleYawOffset=std::remainder(vehicleYawOffset+std::fmax(-.175f,std::fmin(.175f,yawStep)),6.283185307f);
        vehiclePitchOffset=std::fmax(-1.3962634f,std::fmin(1.3962634f,vehiclePitchOffset+std::fmax(-.175f,std::fmin(.175f,pitchStep))));
        const Vec position=Position(vehicleBase);vehicleBase=VehicleHeading(vehicleSample.world);SetPosition(vehicleBase,position);
    }
    // Evaluate in the chassis frame: gun axes must still work on slopes and
    // when a helicopter banks. No accumulated error at native traverse limits.
    const Mat inv=Inverse(vehicleSample.world);
    const Mat a=Mul(vehicleNative,inv),b=Mul(Compose(vehicleBase,reference,f.head,Config().units),inv);
    const Vec forward=Row(a,2),target=Row(b,2);
    out.yawError=std::remainder(std::atan2(target.x,target.z)-std::atan2(forward.x,forward.z),6.283185307f);
    out.pitchError=std::atan2(target.y,std::hypot(target.x,target.z))-std::atan2(forward.y,std::hypot(forward.x,forward.z));
    out.aimValid=std::isfinite(out.yawError+out.pitchError);return out;
}
bool BeginPair(const Runtime::Frame& frame,IDirect3DDevice9* opticsDevice){
    if(pair)return false;
    toyFrame={};
    firingShakePair={};
    if(!installed||!frame.valid||!frame.shouldRender||FlatMenuActive()){CancelTankShellCamera();ResetScopeAds();return false;}
    if(!referenceValid)Recenter(frame);if(!ResolveViews()){ResetScopeAds();static bool warned=false;if(!warned){warned=true;Log("STEREO waiting for verified native world/weapon render views");}return false;}
    for(auto& v:views){if(!Copy(v.bytes,static_cast<BYTE*>(v.object)+0x18,sizeof(v.bytes))||!Read(v.object,0x3C,v.source)||!VehicleFrame(v.source)){ResetScopeAds();return false;}
        v.nearZ=Value<float>(v.object,0x28);v.farZ=v.nearZ+Value<float>(v.object,0x2C);
        if(!std::isfinite(v.nearZ+v.farZ)||v.nearZ<=0||v.farZ<=v.nearZ){ResetScopeAds();return false;}
    }
    // The native renderer copies WORLD -> WEAPON at +30215. Its weapon view
    // still contains the previous frame here. Both eyes must use the fresh
    // world camera, including on the very first frame after deployment.
    views[1].source=views[0].source;
    UpdateHelmetView(frame,views[0].source);
    if(!LocalAlive()&&!helmet.active){ResetScopeAds();return false;}
    UpdateVehicleView(views[0].source,&frame);
    UpdateShellView(frame);
    if(shellPairActive||helmet.active)customPair=false;
    PrepareCabin();
    if(!vehicleViewValid&&!helmet.active&&!shellPairActive)toyFrame=LocalToyFrame();
    firingShakePair=SampleFiringCameraShake(frame,!shellPairActive&&!helmet.active&&!MenuActive());
    static unsigned frames=0;if(++frames<=3||frames%1800==1)Log("CAMERA native frame=%llu position=(%.3f %.3f %.3f) world=%p weapon=%p",frame.id,Position(views[0].source).x,Position(views[0].source).y,Position(views[0].source).z,views[0].object,views[1].object);
    pairFrame=frame;pair=true;
    int timeOfDay,weatherVisibility;
    SettingsMenu::AtmosphereSelection(timeOfDay,weatherVisibility);
    mapAtmosphere.Update(timeOfDay,weatherVisibility);
    viewDistancePair.Begin(views[0],weatherVisibility);PrepareGunCrosshair();PrepareOpticSwap(opticsDevice);PrepareGunScope();UpdateScopeAds();
    if(scopeReady&&Tuning().hideCrosshairAtSights)gunCrosshairAiming=true;
    BeginFullBodyPair();BeginInventoryGear(opticsDevice);
    if(shellPairActive&&shellFlight.cinematic&&!bodyReady){
        // Unsupported soldier geometry must not produce an empty opening
        // shot. Keep the existing bullet follow instead of fabricating a body.
        shellFlight.cinematic=false;bodyCinematic=false;
        ClearSniperCinematicPose();BeginInventoryGear(opticsDevice);
        if(!shellFlight.ending){
            shellFlight.camera=SniperFollowPose(shellFlight.rail,shellFlight.display);
            Vec hit{};float ground=0;void* object=Value<void*>(shellFlight.weak,4);
            if(ShellCameraHit(shellFlight.display,Position(shellFlight.camera),object,hit))ResetShellFlight("cinematic fallback obstructed");
            else{
                Vec camera=Position(shellFlight.camera);
                if(TerrainHeight(camera,ground)&&camera.y<ground+.12f)camera.y=ground+.12f;
                SetPosition(shellFlight.camera,camera);PublishShellSound(frame,GetTickCount64());
            }
        }
        Log("SNIPER189 full cinematic unavailable for current body; existing bullet follow retained");
    }
    bodyDepthShared=bodyReady&&bodyDepthProfile&&(bodyCinematic||Tuning().bodyWeaponDepth);
    // Retained world depth is meaningful only with the SAME near/far mapping.
    // Keep the world's established precision instead of moving its near plane.
    if(bodyDepthShared)views[1].farZ=views[0].farZ/toyFrame.size;
    return true;
}
bool BeginEye(int e){
    if(!pair||e<0||e>1)return false;eyeActive=false;scopePass=false;
    for(auto& v:views)if(!Copy(static_cast<BYTE*>(v.object)+0x18,v.bytes,sizeof(v.bytes)))return false;
    activeEye=e;mountedEyeMask=0;const auto& f=pairFrame.views[e].fov;
    Mat trackedEye=pairFrame.eyes[e];
    if(shellPairActive){
        // Preserve the full HMD pose and rotated stereo IPD. This is a new
        // render reference only; the player's seat/aim reference is untouched.
    }else if(helmet.active){
        SetPosition(trackedEye,Add(Position(helmet.tracking),Sub(Position(trackedEye),Position(pairFrame.head))));
    }else if(!customPair&&vehicleViewValid&&AimedSeat(vehicleSample.role)&&Tuning().gunnerPositionLock){
        // Lock the head center to the live native seat camera. Preserve each
        // tracked eye's offset from that center, including rotated stereo IPD.
        SetPosition(trackedEye,Add(Position(reference),Sub(Position(trackedEye),Position(pairFrame.head))));
    }
    const float seatScale=customPair?cameraVehicle.toySize:vehicleViewValid&&!shellPairActive&&!helmet.active?vehicleSample.toySize:1.f;
    if(seatScale!=1.f){
        const Vec origin=Position(reference);
        SetPosition(trackedEye,Add(origin,Scale(Sub(Position(trackedEye),origin),seatScale)));
    }
    for(int i=0;i<2;++i){auto& v=views[i];v.eye=shellPairActive?Compose(shellFlight.camera,shellFlight.tracking,trackedEye,Config().units):helmet.active?Compose(helmet.camera,helmet.tracking,trackedEye,Config().units):Compose(customPair?customBase:TrackingBase(v.source),reference,trackedEye,Config().units);
        if(firingShakePair.pitch!=0||firingShakePair.yaw!=0){
            Mat head=pairFrame.head;
            if(!customPair&&vehicleViewValid&&AimedSeat(vehicleSample.role)&&Tuning().gunnerPositionLock)SetPosition(head,Position(reference));
            else if(seatScale!=1.f)SetPosition(head,Add(Position(reference),Scale(Sub(Position(head),Position(reference)),seatScale)));
            const Mat center=Compose(customPair?customBase:TrackingBase(views[0].source),reference,head,Config().units);
            v.eye=FiringShake::Apply(v.eye,center,firingShakePair);
        }
        float n=bodyDepthShared?views[0].nearZ:(i==1?std::min(v.nearZ,.006f):v.nearZ);
        if(i==0&&toyFrame.size!=1.f){
            v.eye=toyFrame.Camera(v.eye);
            n*=toyFrame.size;
        }
        if(seatScale!=1.f)n*=seatScale;
        if(!Projection(std::tan(f.angleLeft),std::tan(f.angleRight),std::tan(f.angleUp),std::tan(f.angleDown),n,v.farZ,v.projection)||!Rigid(v.eye))return false;
        const float vertical=std::max(std::abs(std::tan(f.angleUp)),std::abs(std::tan(f.angleDown))),horizontal=std::max(std::abs(std::tan(f.angleLeft)),std::abs(std::tan(f.angleRight)));
        v.cullFov=2*std::atan(vertical);v.aspect=vertical/horizontal;v.eyeNear=n;ApplyLens(v);
    }
    if(customPair&&e==0){
        Mat right=pairFrame.eyes[1];
        const Vec origin=Position(reference);
        SetPosition(right,Add(origin,Scale(Sub(Position(right),origin),seatScale)));
        exteriorEye=CabinOutside(Position(views[0].eye))||CabinOutside(Position(Compose(customBase,reference,right,Config().units)));
        PrepareCabinGeometry(exteriorEye);
    }else if(!customPair)exteriorEye=false;
    exteriorSubmitted=false;
    eyeActive=true;BeginFullBodyEye();gearSubmitted=false;
    static unsigned reports=0;if(reports<4){++reports;const auto& p=views[0].projection;const Vec pos=Position(views[0].eye);Log("EYE index=%d frame=%llu position=(%.4f %.4f %.4f) projection=(%.4f %.4f %.4f %.4f)",e,pairFrame.id,pos.x,pos.y,pos.z,p.m[0][0],p.m[1][1],p.m[2][0],p.m[2][1]);}
    for(auto& v:views){originalSetter(v.object,&v.eye);BuildProjection(v.object,nullptr);}return true;
}
void EndEye(){EndFullBodyEye();}
#ifdef BF2VR_ROAD_SEAT_QA
float CameraQaLean(){return cameraQaLean;}
void CameraQaHands(Runtime::Frame& f){
    memcpy(f.hands,roadQaHands,sizeof(roadQaHands));
    if(driving.control.hands[0].held||driving.control.hands[1].held)
        f.head=Mul(RotateBetween({0,0,1},{0,-.57f,.82f}),f.head);
}
void CheckMovingParts(int eye){
    if(!occupiedSample.root)return;
    const bool wheel=Tuning().immersiveDriving&&driving.control.hands[0].held&&driving.control.hands[1].held;
    if(!wheel&&!cameraQaDriveTank)return;
    void* mesh=Value<void*>(occupiedSample.root,0x38);
    const auto toy=toyDraws.find(mesh);
    void* source=Value<void*>(mesh,0x25C);
    if(toy!=toyDraws.end()&&toy->second.replacement==source&&source)source=toy->second.original;
    void* visible=customPair&&exteriorMesh&&exteriorSubmitted?Value<void*>(exteriorMesh->instance,0x25C):Value<void*>(mesh,0x25C);
    float error=0,oldError=0,palmError=0,rotation=0;
    const int slots[]={wheel?1:5,wheel?4:8};
    for(int slot:slots){
        void* original=Value<void*>(source,4*slot);const auto part=occupiedParts.find(original);
        Mat expected{},sent{},cached{};
        if(part==occupiedParts.end()||!AttachedVehicleWorld(part->second,occupiedSample,expected)||
           !Read(Value<void*>(visible,4*slot),0,sent)||!Read(original,0,cached)){Log("POSEQA missing attachment %s %d",cameraView.model,slot);return;}
        const Vec tip={0,0,1};
        error=std::max(error,Length(Sub(Point(tip,sent),Point(tip,expected))));
        const auto it=occupiedBundles.find(mesh);
        if(it==occupiedBundles.end()||it->second.sampled.size()<=size_t(slot)){Log("POSEQA missing sampled mesh %s",cameraView.model);return;}
        cached=it->second.sampled[slot];
        oldError=std::max(oldError,Length(Sub(Point(tip,cached),Point(tip,expected))));
        if(wheel&&slot==1){
            const Mat inHull=Mul(sent,Inverse(occupiedSample.world));
            static std::string captured[2];
            if(bodySubmitted&&bodyEyeHandMask==3&&std::abs(driving.control.steer)>.085f&&captured[eye]!=cameraView.model){
                char folder[MAX_PATH]{},file[MAX_PATH]{};
                if(GetEnvironmentVariableA("BF2VR_CAMERA_QA_PICTURES",folder,MAX_PATH)){
                    sprintf_s(file,"%s/%s-eye-%d.skin",folder,cameraView.model,eye);
                    FILE* fp=nullptr;
                    if(!fopen_s(&fp,file,"wb")){
                        fwrite(&sent,sizeof(Mat),1,fp);fwrite(&bodyWorld,sizeof(Mat),1,fp);
                        fwrite(bodyBones,sizeof(Mat),80,fp);fclose(fp);captured[eye]=cameraView.model;
                    }
                }
            }
            const Vec tangent=Row(inHull,(driving.rotationAxis+1)%3);
            rotation=std::atan2(Dot(Cross(driving.zero,tangent),driving.axis),Dot(driving.zero,tangent))*57.29578f;
            for(int h=0;h<2;++h){
                Mat palm{};
                if(!bodySubmitted||!bodyUnified||!BodyPalmPose(bodyBones,h,palm)){palmError=100.f;break;}
                palmError=std::max(palmError,Length(Sub(Point(Position(palm),bodyWorld),Point(Position(driving.latchedPalm[h]),sent))));
            }
        }
    }
    if(cameraQaDriveTank){
        Mat socket{};
        if(!AttachedVehicleWorld(RoadSeatCamera(occupiedSample.seat),occupiedSample,socket)){Log("POSEQA missing tank camera");return;}
        const auto& v=cameraView.placement.value;
        const Vec eyePoint=Add(Position(socket),Direction(Scale({v[0],v[1],v[2]},occupiedSample.toySize),customAttachment));
        error=std::max(error,Length(Sub(eyePoint,Position(customBase))));
    }
    Log("POSEQA %s eye=%d part=%.5f cached=%.5f palm=%.5f body=%d draw=%u hands=%u wheel=%.3f",cameraView.model,eye,error,oldError,palmError,bodyReady,bodyEyeDraws,bodyEyeHandMask,rotation);
}
int CheckVehicleCameraEye(int eye){
    if((!vehicleViewValid&&!customPair)||!cameraView.model[0])return 0;
    static std::string previous[2];static ULONGLONG sampled[2]{};
    char signature[256];
    const int geo=customRootMesh?Value<int>(customRootMesh,0x28C):-1;
    const bool exterior=cabinModel&&((exteriorSubmitted&&exteriorMesh&&Value<int>(exteriorMesh->instance,0x28C)==cabinModel->worldGeometry)||
        geo==cabinModel->worldGeometry);
    sprintf_s(signature,"%s/%s slot=%d enabled=%d outside=%d exterior=%d geometry=%d mode=%d",cameraView.model,
        cameraView.seat,cameraView.slot,customPair,exteriorEye,exterior,geo,cameraView.mode);
    const auto now=GetTickCount64();
    if(previous[eye]!=signature||(GetEnvironmentVariableW(L"BF2VR_DRIVE_QA",nullptr,0)&&now-sampled[eye]>400)){
        sampled[eye]=now;
        previous[eye]=signature;Vec position=Position(views[0].eye);
        Log("CAMERAQA eye=%d %s position=%.4f/%.4f/%.4f",eye,signature,position.x,position.y,position.z);
    }
    CheckMovingParts(eye);
    if(!strcmp(cameraView.model,"usjep_hmmwv")&&bodySubmitted&&bodyEyeHandMask==3&&
       driving.control.hands[0].held&&driving.control.hands[1].held&&std::abs(driving.control.steer)>.085f)return 2;
    Mat maskProjection{};
    if(customPair&&!strcmp(cameraView.model,"ustnk_m1a2")&&cameraView.placement.value[1]>.049f&&cameraView.placement.value[1]<.051f){
        const bool mask=MountedSightProjection(maskProjection);
        static unsigned seen=0;if(!(seen&(1u<<eye))){
            seen|=1u<<eye;Log("CAMERAQA close hatch eye=%d hull=%d mask=%d hud=%d",eye,exterior,mask,VehicleHud());
        }
        return exterior&&!mask&&VehicleHud()?1:0;
    }
    return 0;
}
#endif
void EndPair(){shellPairActive=false;viewDistancePair.End();scopePass=scopeReady=false;eyeActive=false;gunCrosshairReady=hideFixedInfantryCrosshair=false;bodyReady=bodyDepthShared=false;ReleaseBodyDepth();activeEye=-1;if(!pair)return;for(auto& v:views)Copy(static_cast<BYTE*>(v.object)+0x18,v.bytes,sizeof(v.bytes));pair=false;}
#include "GunScopeCamera.inl"
bool EyeActive(){return eyeActive;}
bool SniperBulletView(Mat& bullet,Mat& eye,Mat& projection){
    if(!pair||!eyeActive||!shellPairActive||!shellFlight.context.infantry||shellFlight.ending||!shellFlight.marker)return false;
    void* object=Value<void*>(shellFlight.weak,4);Vec hit{};
    if(!object||Value<void*>(object,0x7C)!=shellFlight.weak||
       ShellCameraHit(Position(views[0].eye),shellFlight.display,object,hit))return false;
    bullet=Facing(Identity(),shellFlight.direction);SetPosition(bullet,shellFlight.display);
    eye=views[0].eye;projection=views[0].projection;return Rigid(bullet)&&Rigid(eye);
}
bool SniperFlightView(SniperAirView& view){
    view={};
    if(!pair||!eyeActive||!shellPairActive||!shellFlight.context.infantry||shellFlight.ending)return false;
    void* object=Value<void*>(shellFlight.weak,4);Vec hit{};
    if(!object||Value<void*>(object,0x7C)!=shellFlight.weak||
       ShellCameraHit(Position(views[0].eye),shellFlight.display,object,hit))return false;
    view.bullet=Facing(Identity(),shellFlight.direction);SetPosition(view.bullet,shellFlight.display);
    view.eye=views[0].eye;view.projection=views[0].projection;view.marker=shellFlight.marker;
    view.seconds=float(shellFlight.sampleTick-shellFlight.viewStart)*.001f;
    view.travelled=Length(Sub(shellFlight.display,shellFlight.launch));
    return Rigid(view.bullet)&&Rigid(view.eye)&&std::isfinite(view.travelled);
}
bool SniperMuzzleView(Mat& muzzle,Mat& eye,Mat& projection,int& artwork,float& seconds){
    artwork=0;seconds=0;
    if(!pair||!eyeActive||!shellPairActive||!shellFlight.context.infantry||!shellFlight.cinematic||
       shellFlight.ending||!bodyCinematic||!bodyReady||!cinematicRifleShot.valid||!cinematicRifleShot.muzzleArt)return false;
    seconds=float(shellFlight.sampleTick-shellFlight.viewStart)*.001f;
    if(SniperAir::FlashOpacity(seconds)<=0)return false;
    muzzle=cinematicRifleShot.muzzle;eye=views[0].eye;projection=views[0].projection;
    Vec hit{};if(!Rigid(muzzle)||!Rigid(eye)||WorldSegment(Position(eye),Position(muzzle),shellFlight.context.owner,hit))return false;
    artwork=cinematicRifleShot.muzzleArt;return true;
}
unsigned BodySlotMarkers(BodySlotMarker (&markers)[7]){
    const bool preview=SlotPreviewCurrent();const auto& slots=preview?slotLayoutPreview:bodySlots;
    if(!pair||!eyeActive||helmet.active||!slots.valid||(!preview&&!Tuning().bodySlots&&!CurrentRoadSeat(slots.owner))||slots.origin!=pairFrame.origin||
       pairFrame.tick<slots.tick||pairFrame.tick-slots.tick>150)return 0;
    const auto& projection=views[0].projection;const Mat inv=Inverse(views[toyFrame.size==1.f?0:1].eye);
    const bool lookingDown=Row(pairFrame.head,2).y<-.45f;unsigned count=0;
    for(int i=0;i<7;++i){
        if(preview&&i!=previewSlot)continue;
        if(!preview&&(gearSlots[i]||InventoryItemAway(slots.items[i],pairFrame.tick)||(!InventoryStowed(slots.owner)&&Value<int>(slots.owner,0x1E0)==slots.items[i])))continue;
        if(!preview&&(!slots.items[i]||(!lookingDown&&Length(Sub(Position(pairFrame.hands[1].grip),Position(slots.anchors[i])))>.30f)))continue;
        const Mat world=Compose(TrackingBase(views[0].source),reference,slots.anchors[i],Config().units);
        const Vec p=Point(Position(world),inv);if(!std::isfinite(p.x+p.y+p.z)||p.z<.07f*Config().units)continue;
        BodySlotMarker m{};m.x=p.x/p.z*projection.m[0][0]+projection.m[2][0];m.y=p.y/p.z*projection.m[1][1]+projection.m[2][1];
        const float radius=preview?.055f:.018f;
        m.sx=radius*Config().units/p.z*projection.m[0][0];m.sy=radius*Config().units/p.z*projection.m[1][1];m.editing=preview;
        m.item=slots.items[i];m.hovered=slots.hover==i;
        if(std::abs(m.x)<1&&std::abs(m.y)<1)markers[count++]=m;
    }
    return count;
}
Mat EyeProjection(){return eyeActive?views[0].projection:Identity();}
bool DefibIndicator(float& x,float& y,float& sx,float& sy,float& progress,bool& ready){
    AcquireSRWLockShared(&defibLock);const auto indicator=defib;ReleaseSRWLockShared(&defibLock);
    if(!eyeActive||!pair||!Tuning().physicalDefib||!indicator.owner||indicator.owner!=Soldier()||
       indicator.weapon!=handWeapon||InventoryStowed(indicator.owner)||pairFrame.tick<indicator.tick||pairFrame.tick-indicator.tick>150)return false;
    if(!indicator.phase&&!indicator.together)return false;
    Mat marker=Identity();SetPosition(marker,Add(Scale(Add(Position(pairFrame.hands[0].grip),Position(pairFrame.hands[1].grip)),.5f),{0,.13f,0}));
    const Mat world=Compose(TrackingBase(views[0].source),reference,marker,Config().units);
    const Vec p=Point(Position(world),Inverse(views[toyFrame.size==1.f?0:1].eye));if(p.z<.08f||!std::isfinite(p.x+p.y+p.z))return false;
    const auto& projection=views[0].projection;
    x=p.x/p.z*projection.m[0][0]+projection.m[2][0];y=p.y/p.z*projection.m[1][1]+projection.m[2][1];
    sx=.055f*Config().units/p.z*projection.m[0][0];sy=.008f*Config().units/p.z*projection.m[1][1];
    ready=indicator.phase>0;progress=ready?1.f:std::min(1.f,std::min(indicator.rubMs/1250.f,indicator.rubDistance/.22f));
    return std::abs(x)<1&&std::abs(y)<1;
}
void GunCrosshairAvailable(bool available){gunCrosshairAvailable=available;if(!available)gunCrosshairReady=false;}
bool GunCrosshair(float& x,float& y,float& halfWidth,float& halfHeight,float& hitAlpha,DWORD& hitColor,bool& drawReticle){
    hitAlpha=0;hitColor=gunHitColor;drawReticle=false;
    if(!pair||!eyeActive||!gunCrosshairReady)return false;
    drawReticle=!gunCrosshairAiming;
    if(gunHitSampled)hitAlpha=gunHitAlpha;
    if(!drawReticle&&hitAlpha<=.001f)return false;
    Vec p=Point(gunCrosshairPoint,Inverse(views[0].eye));
    Mat markerProjection=views[0].projection;
    if(!drawReticle&&hitAlpha>.001f){
        ScopeView lens{};Mat intoEye{},projection{};Vec eye{};float visibility=0;
        if(ScopeEye(lens,intoEye,projection,eye,visibility)){
            // Match the scope shader's finite bore-zero reticle, including
            // measured/canted DZB2 glass and the weapon camera projection.
            const Vec zero=lens.geometry?Point({0,0,100},Inverse(lens.aperture)):Vec{0,0,100};
            const float dz=zero.z-eye.z;
            if(dz>1.f){
                const Vec onGlass=Add(eye,Scale(Sub(zero,eye),(lens.center.z-eye.z)/dz));
                p=Point(onGlass,intoEye);markerProjection=projection;
            }
        }
    }
    if(!std::isfinite(p.x+p.y+p.z)||p.z<=views[0].eyeNear)return false;
    const Mat& projection=markerProjection;
    x=p.x/p.z*projection.m[0][0]+projection.m[2][0];
    y=p.y/p.z*projection.m[1][1]+projection.m[2][1];
    halfWidth=gunCrosshairRadius*projection.m[0][0];
    halfHeight=gunCrosshairRadius*projection.m[1][1];
    return std::isfinite(x+y+halfWidth+halfHeight)&&std::abs(x)<1&&std::abs(y)<1;
}
bool VehicleHud(){return pair&&vehicleViewValid&&!helmet.active&&LocalAlive()&&!FlatMenuActive();}
unsigned MountedSightArtwork(){return PrepareMountedSightCandidate();}
void MountedSightReady(bool ready){mountedReady=ready&&mountedProfile&&pair;}
bool MountedSightProjection(Mat& projection){
    // Never add a second border when the native draw was not intercepted.
    // Each eye starts with no suppression evidence and earns its own surround.
    if(!mountedReady||!pair||!eyeActive||shellPairActive||helmet.active||customPair)return false;
    if(!mountedEyeMask){static unsigned misses=0;if(misses++<8)Log("SIGHT194 surround withheld: native frame not intercepted eye=%d model=%s",activeEye,mountedProfile?mountedProfile->name:"unknown");return false;}
    projection=views[0].projection;return true;
}
bool HudPlacement(Mat& pose,float& width,float& height){
    if(!pair)return false;
    const auto tuning=Tuning();
    const float fov=tuning.hudFov*.01745329252f,aspect=Value<float>(views[0].bytes,0x30-0x18);
    if(!std::isfinite(fov+aspect)||fov<.2f||fov>2.8f||aspect<.2f||aspect>3.f)return false;
    // Follow the actual tracked head on foot, independently of native recoil.
    // Driver/passenger HUDs stay forward in the attached seat. Mounted sights
    // retain their measured aiming direction relative to the gunner base.
    const float distance=tuning.hudDepth;
    // The shoulder wheel stays in front of the headset even in a turned
    // vehicle seat. Closing it restores the normal seat-relative HUD pose.
    pose=RadioOverlayActive()?pairFrame.head:vehicleViewValid?(AimedSeat(vehicleSample.role)?Mul(Mul(views[0].source,Inverse(vehicleBase)),reference):
        vehicleSample.freeLook?Mul(Mul(Mul(vehicleLocal,vehicleSample.world),Inverse(vehicleBase)),reference):reference):pairFrame.head;
    SetPosition(pose,Position(pairFrame.head));SetPosition(pose,Point({0,0,distance},pose));
    height=2*distance*std::tan(fov*.5f)*tuning.hudScale;width=height/aspect;return Rigid(pose);
}
}}
