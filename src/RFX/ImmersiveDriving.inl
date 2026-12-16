// Local driver only. Discover a PIYaw steering bundle with native two-hand IK
// in the occupied PCO's controlled list. No mod/vehicle-name allowlist, asset
// edits, hull transform writes, or changes to tank/aircraft controls.
bool drivingProfile=false;
using DrivingUpdate=void(__thiscall*)(void*,void*,const void*,float,unsigned);
DrivingUpdate originalDrivingUpdate=nullptr;
struct DrivingState {
    float vehicleSize=1.f;
    void* owner=nullptr;void* weak=nullptr;void* seat=nullptr;void* definition=nullptr;
    void* wheel=nullptr;void* wheelDefinition=nullptr;
    std::uint64_t origin=0,generation=0;ULONGLONG tick=0,attempt=0;
    Mat localWheel{},gripBasis[2]{},latchedPalm[2]{};Vec contact[2]{},axis{},zero{};int rotationAxis=2;bool roundWheel=false,posedGrips=false;
    float lock=1.30899694f,throttle=0;bool ready=false,enabled=false,triggers=true,horn=false,hornAvailable=false,pedalArmed[2]{};
    DrivingControls::Wheel control{};
} driving;
struct SteeringMeshContacts {int mod;const char* model;const char* part;bool circular;Vec grip[2];};
const SteeringMeshContacts steeringMeshes[]={
#include "SteeringRims.inl"
};
SRWLOCK drivingLock=SRWLOCK_INIT;
PVOID volatile drivingSeatPublished=nullptr;
void SampleDriverAxes(void* seat,RoadPlayerInput& packet){
    if(!seat||seat!=InterlockedCompareExchangePointer(&drivingSeatPublished,nullptr,nullptr))return;
    AcquireSRWLockShared(&drivingLock);
    if(driving.seat==seat&&driving.enabled&&GetTickCount64()-driving.tick<=150){
        if(driving.ready||driving.control.steer!=0){packet.axis[0]=driving.control.steer;packet.mask[0]|=1;}
        if(driving.ready||driving.throttle!=0){packet.axis[3]=driving.throttle;packet.mask[0]|=8;}
    }
    ReleaseSRWLockShared(&drivingLock);
}
void ClearDriving(){
    InterlockedExchangePointer(&drivingSeatPublished,nullptr);
    AcquireSRWLockExclusive(&drivingLock);driving={};ReleaseSRWLockExclusive(&drivingLock);
}
bool DrivingWheelOwned(void* wheel,void* seat){
    if(Value<void*>(wheel)!=game+0x507848||(Value<unsigned>(wheel,4)&1))return false;
    void* parent=wheel;
    for(unsigned n=0;n<24&&parent;++n){
        void* next=Value<void*>(parent,0x28);if(next==parent)return false;parent=next;
        if(parent==seat)return true;if(Value<void*>(parent)==game+0x4F2430)return false;
    }
    return false;
}
// Native template vfunc22 (BF2+31C4D0) uses this read-only red/black map.
// Walk it with a fixed bound instead of calling an engine component factory.
void* DrivingIK(void* definition){
    if(Value<void*>(Value<void*>(definition),0x58)!=game+0x31C4D0)return nullptr;
    const unsigned id=Value<unsigned>(game,0x51C420);if(!id)return nullptr;
    void* head=Value<void*>(definition,0x50);void* node=Value<void*>(head,4);
    for(unsigned i=0;node&&node!=head&&i<64;++i){
        if(Value<BYTE>(node,0x15))return nullptr;
        const unsigned key=Value<unsigned>(node,0x0C);
        if(key==id){void* ik=Value<void*>(node,0x10);return Value<void*>(ik)==game+0x4FF308?ik:nullptr;}
        void* next=Value<void*>(node,key<id?8:0);if(next==node)return nullptr;node=next;
    }
    return nullptr;
}
bool DrivingWheel(DrivingState& d,const VehicleSample& s){
    // Driver/root ownership excludes other occupants and mounted weapons.
    if(s.seat!=s.root||s.aircraft||(s.personalWeapon&&!s.roadWeapon)||s.remoteCamera||s.role==VehicleRole::Pilot)return false;
    void* sentinel=Value<void*>(s.seat,0x1A8);void* node=Value<void*>(sentinel);
    if(!sentinel||!node)return false;
    for(unsigned count=0;node!=sentinel&&count<256;++count){
        void* wheel=Value<void*>(node,8);void* def=Value<void*>(wheel,0x14);
        if(Value<void*>(wheel)==game+0x507848&&Value<void*>(Value<void*>(def),16)==game+0x23CAC0){
            int axis=-1;
            // PIYaw is packet axis 0. Wheel roll or handlebar yaw/pitch are
            // authored separately; the car's road steering still uses PIYaw.
            for(int a=0;a<3;++a)if(Value<int>(def,0x28C+a*4)==0)axis=a;
            void* ik=axis>=0?DrivingIK(def):nullptr;
            Mat world{},left{},right{};Vec lp{},rp{};
            bool contacts=ik&&Read(ik,0x0C,lp)&&Read(ik,0x64,rp)&&Read(ik,0x18,left)&&Read(ik,0x70,right);
            if(!contacts&&axis==2&&!strcmp(s.name,"xpak_forklift")){
                char part[80]{};
                if(VehicleTemplateName(def,part)&&!strcmp(part,"xpak_forklift_steering")){
                    // Special Forces provides no hand IK on this wheel.
                    // Grip positions are the outer left/right rim vertices
                    // of the cockpit mesh, part 8, in steering-shaft space.
                    left=right=Identity();
                    lp=Scale({-.16769f,-.00132f,-.80837f},s.bakedSize);
                    rp=Scale({ .16924f,-.01941f,-.80476f},s.bakedSize);
                    contacts=true;
                }
            }
            if(contacts&&
               Rigid(left)&&Rigid(right)&&Length(Sub(lp,rp))>.12f*s.bakedSize&&Length(Sub(lp,rp))<1.3f*s.bakedSize&&
               Length(lp)<2*s.bakedSize&&Length(rp)<2*s.bakedSize&&AttachedVehicleWorld(wheel,s,world)){
                const bool owned=DrivingWheelOwned(wheel,s.seat);
                const float rate=Value<float>(def,0x250+axis*4);
                if(owned&&std::isfinite(rate)&&std::abs(rate)>.1f&&std::abs(rate)<=720){
                    SetPosition(left,Scale(lp,s.rootScale));SetPosition(right,Scale(rp,s.rootScale));
                    d.localWheel=Mul(world,Inverse(s.world));d.rotationAxis=axis==0?1:axis==1?0:2;
                    // BF2's IK coordinates locate the wrists. The rim is
                    // several centimetres in front of them on many vehicles.
                    d.contact[0]=Position(left);d.contact[1]=Position(right);
                    d.roundWheel=d.rotationAxis==2;
                    char partName[80]{};bool measured=false;
                    if(VehicleTemplateName(def,partName))for(const auto& mesh:steeringMeshes)
                        if(mesh.mod==NativeOpticMod()&&!strcmp(mesh.model,s.name)&&!strcmp(mesh.part,partName)){
                            d.roundWheel=mesh.circular;measured=true;
                            for(int h=0;h<2;++h)d.contact[h]=Scale(mesh.grip[h],s.toySize);
                            break;
                        }
                    // Convert the authored wrist rotation into the same anatomical
                    // palm frame used to render the visible driver's hands.
                    Mat bones[80]{};
                    const bool posed=Copy(bones,Value<Mat*>(Value<void*>(s.owner,0x290),0x10),sizeof(bones));
                    for(int h=0;h<2;++h){
                        Mat palm{};
                        d.gripBasis[h]=Identity();
                        if(posed&&BodyPalmPose(bones,h,palm)){
                            if(ik){
                                Mat wristToPalm=Mul(palm,Inverse(bones[h?35:20]));
                                SetPosition(wristToPalm,Scale(Position(wristToPalm),s.toySize));
                                d.gripBasis[h]=Mul(wristToPalm,h?right:left);
                                if(!measured)d.contact[h]=Position(d.gripBasis[h]);
                            }
                            else{
                                Mat soldier;
                                if(AttachedVehicleWorld(s.owner,s,soldier))d.gripBasis[h]=Mul(Mul(palm,soldier),Inverse(world));
                            }
                        }
                    }
                    d.axis=Row(d.localWheel,d.rotationAxis);
                    d.zero=Row(d.localWheel,(d.rotationAxis+1)%3);
                    d.lock=std::copysign((axis==2?75.f:35.f)*.01745329252f,rate);
                    d.wheel=wheel;d.wheelDefinition=def;
                    // A horn is a native child (sound or firearm). Do not
                    // turn R3 into firing a cannon on an armed wheeled truck.
                    void* pending[256]{};unsigned queued=0,visited=0;
                    pending[queued++]=Value<void*>(s.seat,0x30);
                    while(queued&&visited++<256){
                        void* item=pending[--queued];if(!item)continue;
                        char childName[80]{};
                        if(s.role==VehicleRole::Vehicle&&VehicleTemplateName(Value<void*>(item,0x14),childName)&&strstr(childName,"horn"))d.hornAvailable=true;
                        if(queued<254){pending[queued++]=Value<void*>(item,0x2C);if(Value<void*>(item)!=game+0x4F2430)pending[queued++]=Value<void*>(item,0x30);}
                    }
                    char name[80]{};VehicleTemplateName(def,name);Log("DRIVE172 native steering seat=%s wheel=%s axis=%d lock=%.1f horn=%d",s.name,name,axis,d.lock*57.2957795f,d.hornAvailable?1:0);
                    return true;
                }
            }
        }
        void* next=Value<void*>(node);if(!next||next==node)return false;node=next;
    }
    return false;
}
bool LiveDriving(const DrivingState& d,ULONGLONG now){
    return d.enabled&&d.ready&&d.tick&&now>=d.tick&&now-d.tick<=150&&d.generation==referenceGeneration&&
        d.weak==Value<void*>(Player(),0xCC)&&Value<void*>(d.weak,4)==d.owner&&
        Value<void*>(Value<void*>(Player(),0x80),4)==d.seat&&Value<void*>(d.seat,0x14)==d.definition&&
        DrivingWheelOwned(d.wheel,d.seat)&&Value<void*>(d.wheel,0x14)==d.wheelDefinition;
}
bool DrivingGripInput(const Runtime::Frame& f){
    if(!Tuning().immersiveDriving||!Config().hands||!f.valid||!f.focused||!LocalAlive())return false;
    DrivingState d{};AcquireSRWLockShared(&drivingLock);d=driving;ReleaseSRWLockShared(&drivingLock);
    d.enabled=true;
    // Reserve grip/trigger chords before the shoulder-radio handler can
    // consume this frame's gas press, including simultaneous grip + trigger.
    return d.origin==f.origin&&LiveDriving(d,GetTickCount64())&&
        ((std::isfinite(f.hands[0].squeeze)&&f.hands[0].squeeze>.4f)||
         (std::isfinite(f.hands[1].squeeze)&&f.hands[1].squeeze>.4f));
}
bool PreferRoadForegrip(const Runtime::Frame&,void* owner,float wheelDistance);
Vec DrivingContact(const DrivingState& d,int h,Vec localHand){
    const Vec socket=d.contact[h];
    if(!d.roundWheel)return socket;
    const Vec axis=Row(Identity(),d.rotationAxis),center=Scale(axis,Dot(socket,axis));
    const float radius=Length(Sub(socket,center));
    const Vec radial=Sub(localHand,Scale(axis,Dot(localHand,axis)));const float reach=Length(radial);
    if(reach<.001f*d.vehicleSize)return socket;
    return Add(center,Scale(radial,radius/reach));
}
Mat WheelGripPose(const DrivingState& d,int h,Vec contact){
    Mat pose=d.gripBasis[h];
    if(d.roundWheel){
        const Vec shaft=Row(Identity(),d.rotationAxis);
        const Vec center=Scale(shaft,Dot(contact,shaft));
        const Vec from=Unit(Sub(d.contact[h],center)),to=Unit(Sub(contact,center));
        const float c=Dot(from,to),s=Dot(Cross(from,to),shaft);
        for(int i=0;i<3;++i){
            const Vec v=Row(pose,i);
            const Vec rotated=Add(Add(Scale(v,c),Scale(Cross(shaft,v),s)),Scale(shaft,Dot(shaft,v)*(1.f-c)));
            pose.m[i][0]=rotated.x;pose.m[i][1]=rotated.y;pose.m[i][2]=rotated.z;
        }
    }
    SetPosition(pose,contact);return pose;
}
bool WheelPalm(const DrivingState& d,const VehicleSample& seat,int h,Mat& palm){
    if(!d.control.hands[h].held||d.owner!=seat.owner||d.seat!=seat.seat)return false;
    Mat wheel;
    if(!AttachedVehicleWorld(d.wheel,seat,wheel))return false;
    palm=Mul(d.latchedPalm[h],wheel);return Rigid(palm);
}
bool UpdateDriving(const Runtime::Frame& f,bool actions,bool horn,bool& nativeForward,bool& nativeHorn){
    nativeForward=nativeHorn=false;
    const bool immersive=Tuning().immersiveDriving;
    if(!drivingProfile||!Config().hands||!referenceValid||!f.valid||!f.focused||!LocalAlive()||FlatMenuActive()){
        ClearDriving();return false;
    }
    VehicleSample sample{};
    if(!ReadVehicle(sample)){ClearDriving();return false;}
    if(!immersive){
        // A driver who can draw an infantry kit may have the soldier's
        // keyboard map active. Publish the stick to the occupied vehicle.
        if(!actions||sample.root!=sample.seat||sample.aircraft||AimedSeat(sample.role)){ClearDriving();return false;}
        const auto& stick=f.hands[0];
        DrivingState standard{};standard.seat=sample.seat;standard.enabled=true;standard.tick=GetTickCount64();
        if(stick.stickActive&&std::isfinite(stick.stickX+stick.stickY)){
            if(std::abs(stick.stickX)>Config().moveDeadzone)standard.control.steer=DrivingControls::Bound(stick.stickX,-1.f,1.f);
            if(std::abs(stick.stickY)>Config().moveDeadzone)standard.throttle=DrivingControls::Bound(stick.stickY,-1.f,1.f);
        }
        AcquireSRWLockExclusive(&drivingLock);driving=standard;ReleaseSRWLockExclusive(&drivingLock);
        InterlockedExchangePointer(&drivingSeatPublished,sample.seat);return false;
    }
    const auto now=GetTickCount64();DrivingState d{};
    AcquireSRWLockShared(&drivingLock);d=driving;ReleaseSRWLockShared(&drivingLock);
    const bool triggers=Tuning().drivingThrottle<.5f;
    if(d.owner!=sample.owner||d.weak!=sample.weak||d.seat!=sample.seat||d.definition!=sample.definition||
       d.origin!=f.origin||d.generation!=referenceGeneration||d.triggers!=triggers||std::abs(d.vehicleSize-sample.toySize)>.001f){
        d={};d.owner=sample.owner;d.weak=sample.weak;d.seat=sample.seat;d.definition=sample.definition;
        d.origin=f.origin;d.generation=referenceGeneration;d.triggers=triggers;d.vehicleSize=sample.toySize;
    }
    if(!d.ready&&(!d.attempt||now-d.attempt>1000)){d.attempt=now;d.ready=DrivingWheel(d,sample);}
    if(!d.ready){AcquireSRWLockExclusive(&drivingLock);driving=d;ReleaseSRWLockExclusive(&drivingLock);InterlockedExchangePointer(&drivingSeatPublished,nullptr);return false;}
    Mat wheel{};
    if(!DrivingWheelOwned(d.wheel,d.seat)||Value<void*>(d.wheel,0x14)!=d.wheelDefinition||!AttachedVehicleWorld(d.wheel,sample,wheel)){ClearDriving();return false;}
    const Mat invHull=Inverse(sample.world),wheelInHull=Mul(wheel,invHull);
    const Vec center=Position(wheelInHull);
    // Input runs before this pair's camera refresh. Remove the hull from the
    // SAME cached camera sample; mixing a previous camera with a current hull
    // would make vehicle motion look like hand movement on the wheel.
    const bool editedView=customPair&&SameVehicle(sample,cameraVehicle);
    const bool trackedView=editedView||(vehicleViewValid&&SameVehicle(sample,vehicleSample));
    const Mat tracking=editedView?Mul(customBase,Inverse(cameraVehicle.world)):
        trackedView?Mul(vehicleBase,Inverse(vehicleSample.world)):Identity();
    if(!actions){d.control={};d.pedalArmed[0]=d.pedalArmed[1]=false;d.throttle=0;d.horn=false;}
    else{
        for(int h=0;h<2;++h){
            const auto& hand=f.hands[h];const Mat grip=Compose(tracking,reference,hand.grip,Config().units);
            const Vec pivot=Position(tracking);
            Mat gripLocal=grip;
            SetPosition(gripLocal,Add(pivot,Scale(Sub(Position(grip),pivot),sample.toySize)));
            gripLocal=Mul(gripLocal,Inverse(wheelInHull));
            const Vec rim=DrivingContact(d,h,Position(gripLocal));
            Vec contact=Point(rim,wheelInHull),inputCenter=center;
            if(sample.toySize!=1.f){
                contact=Add(pivot,Scale(Sub(contact,pivot),1.f/sample.toySize));
                inputCenter=Add(pivot,Scale(Sub(center,pivot),1.f/sample.toySize));
            }
            const bool carrying=sample.roadWeapon&&!InventoryStowed(d.owner);
            const bool foregrip=carrying&&h==0&&hand.squeeze>.65f&&!d.control.hands[h].held&&
                PreferRoadForegrip(f,d.owner,Length(Sub(Position(grip),contact)));
            if(d.control.Update(h,trackedView&&hand.gripValid,hand.squeeze,Position(grip),contact,inputCenter,d.axis,d.zero,d.lock,
                                carrying&&(h==1||foregrip),d.roundWheel?.09f:.18f)){
                d.latchedPalm[h]=WheelGripPose(d,h,rim);
                Runtime::Haptic(h,.25f,35);
            }
            if(!hand.gripValid||!std::isfinite(hand.trigger))d.pedalArmed[h]=false;
            else if(hand.trigger<.1f)d.pedalArmed[h]=true;
        }
        const auto& l=f.hands[0];const auto& r=f.hands[1];
        const bool held=d.control.Resolve(d.axis,d.zero,d.lock);
        const float brake=d.pedalArmed[0]?DrivingControls::Pedal(l.trigger):0;
        const float gas=d.pedalArmed[1]?DrivingControls::Pedal(r.trigger):0;
        const float stick=l.stickActive&&std::isfinite(l.stickY)&&std::abs(l.stickY)>.15f?DrivingControls::Bound(l.stickY,-1.f,1.f):0;
        d.throttle=triggers&&(brake>0||gas>0)?(brake>0?-brake:gas):stick;
        if(!held&&l.stickActive&&std::isfinite(l.stickX)&&std::abs(l.stickX)>.15f)
            d.control.steer=DrivingControls::Bound(l.stickX,-1.f,1.f);
        d.horn=horn&&d.hornAvailable&&(!sample.roadWeapon||InventoryStowed(d.owner));
    }
    d.enabled=actions;d.tick=now;
    // Sprint is decided by BF2+EE050 before the vehicle axis callback. Horns
    // are trigger events (Car_horn is a SingleFireComp), not just PIFire's
    // float value. Feed both through the ordinary input mapper as well.
    nativeForward=actions&&d.throttle>0;
    nativeHorn=actions&&d.horn;
    AcquireSRWLockExclusive(&drivingLock);driving=d;ReleaseSRWLockExclusive(&drivingLock);
    InterlockedExchangePointer(&drivingSeatPublished,actions?d.seat:nullptr);return true;
}
void __fastcall DrivingVehicleUpdate(void* seat,void*,void* context,const void* input,float seconds,unsigned flags){
#ifdef BF2VR_ROAD_SEAT_QA
    if(seat==roadActiveSeat.load()){
        static ULONGLONG next=0;if(GetTickCount64()>next){next=GetTickCount64()+1000;
            Log("ROADQA drivetrain axis=%.3f throttle=%.3f held=%d published=%d rawFocus=%d",Value<float>(input,12),driving.throttle,driving.control.hands[0].held,drivingSeatPublished==seat,GetForegroundWindow()==GetActiveWindow());}
    }
#endif
    if(seat!=InterlockedCompareExchangePointer(&drivingSeatPublished,nullptr,nullptr)){
        originalDrivingUpdate(seat,context,input,seconds,flags);return;
    }
    DrivingState d{};AcquireSRWLockShared(&drivingLock);d=driving;ReleaseSRWLockShared(&drivingLock);
    DWORD foreground=0;GetWindowThreadProcessId(GetForegroundWindow(),&foreground);
    if(!Tuning().immersiveDriving||!LocalAlive()||FlatMenuActive()||foreground!=GetCurrentProcessId()||
       !LiveDriving(d,GetTickCount64())||!std::isfinite(seconds)||seconds<=0||seconds>.1f){
        originalDrivingUpdate(seat,context,input,seconds,flags);return;
    }
    struct Packet{float axis[64];unsigned mask[6];} packet{};
    static_assert(sizeof(Packet)==0x118,"native BF2 input");
    if(!Copy(&packet,input,sizeof(packet))){originalDrivingUpdate(seat,context,input,seconds,flags);return;}
    packet.axis[0]=d.control.steer;packet.axis[3]=d.throttle;packet.mask[0]|=9;
    // BF2 wheeled horns use PIFire. In trigger-pedal mode reserve this route
    // for R3; in stick-pedal mode retain right-trigger native firing too.
    if(CurrentRoadSeat(d.owner)==seat||d.triggers||d.horn){
        packet.axis[roadPrimaryFire]=d.horn?1.f:0.f;packet.mask[0]|=1u<<roadPrimaryFire;
    }
    if(d.triggers){packet.axis[roadAltFire]=0;packet.mask[0]|=1u<<roadAltFire;}
    originalDrivingUpdate(seat,context,&packet,seconds,flags);
}
bool InstallDriving(){
    const BYTE entry[]={0x55,0x8B,0xEC,0x81,0xEC,0x1C,1,0,0};
    const BYTE copy[]={0x8B,0x75,0x0C,0x8B,0x83,0x54,1,0,0,0xB9,0x46,0,0,0};
    const BYTE ikPosition[]={0x8D,0x41,0x0C,0xC3};
    const BYTE rightPosition[]={0x8D,0x41,0x64,0xC3};
    const BYTE rollInput[]={0x8B,0x81,0x94,2,0,0,0xC3};
    const BYTE map[]={0x55,0x8B,0xEC,0x51,0x56,0x8B,0xF1,0x8D,0x45,8};
    if(!vehicleProfile||Value<void*>(game,0x4F2430+63*4)!=game+0x1F81D0||
       !Match(game+0x1F826B,copy,sizeof(copy))||!Match(game+0x25DDD0,ikPosition,sizeof(ikPosition))||
       !Match(game+0x24E840,rightPosition,sizeof(rightPosition))||!Match(game+0x23CB30,rollInput,sizeof(rollInput))||
       !Match(game+0x31C4D0,map,sizeof(map)))return false;
    return Jump(game+0x1F81D0,entry,sizeof(entry),reinterpret_cast<void*>(&DrivingVehicleUpdate),reinterpret_cast<void**>(&originalDrivingUpdate));
}
