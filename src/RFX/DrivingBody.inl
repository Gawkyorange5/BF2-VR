// Additional, head-masked local render instance. Seated legs/hips/spine are
// native; only the clone's arm branches receive tracked controller targets.
// Do not run on-foot height/yaw fitting against a seated animation.
void* seatedBodySeat=nullptr;void* seatedBodyRoot=nullptr;
void SeatGripOrientation(DrivingState& d,const VehicleSample& seat){
    if(d.posedGrips)return;
    Mat wheel;
    if(!AttachedVehicleWorld(d.wheel,seat,wheel))return;
    const Mat intoWheel=Mul(bodyWorld,Inverse(wheel));
    for(int h=0;h<2;++h){
        Mat native{};
        if(!BodyPalmPose(bodyBones,h,native))return;
        SetPosition(native,Scale(Position(native),seat.toySize));
        native=Mul(native,intoWheel);
        const Vec at=Position(native),neutral=d.contact[h];
        if(Length(Sub(neutral,at))>.25f*seat.toySize)return;
        // BF2 has now evaluated the seated animation. Preserve its wrist
        // and finger attitude, correcting for where on the rim it placed
        // the native hand before the player's tracked grip is applied.
        d.gripBasis[h]=native;
        if(d.roundWheel){
            const Vec shaft=Row(Identity(),d.rotationAxis);
            const Vec projected=Add(Sub(at,Scale(shaft,Dot(at,shaft))),Scale(shaft,Dot(neutral,shaft)));
            if(Length(Sub(projected,Scale(shaft,Dot(neutral,shaft))))<.02f*seat.toySize)return;
            d.contact[h]=projected;
            d.gripBasis[h]=WheelGripPose(d,h,neutral);
            d.contact[h]=neutral;
        }
    }
    AcquireSRWLockExclusive(&drivingLock);
    if(driving.wheel==d.wheel&&driving.seat==d.seat&&driving.weak==d.weak){
        for(int h=0;h<2;++h){
            driving.gripBasis[h]=d.gripBasis[h];
            if(driving.control.hands[h].held)
                driving.latchedPalm[h]=WheelGripPose(driving,h,Position(driving.latchedPalm[h]));
        }
        driving.posedGrips=true;d=driving;
    }
    ReleaseSRWLockExclusive(&drivingLock);
}
bool SeatedBodyView(const VehicleSample& s){
    if(s.remoteCamera)return false;
    char rootName[80]{};if(!VehicleTemplateName(Value<void*>(s.root,0x14),rootName))return false;
    // The quad's native camera sits inside its seated torso; omit only this body.
    if(!strcmp(rootName,"xpak_atv"))return false;
    static const char* const closed[]={
#include "ClosedVehicleBodyProfiles.inl"
    };
    for(const char* name:closed)if(!strcmp(rootName,name)){
        // Some mod trucks use the armored category for weapons/AI, despite
        // having a real cab. A verified cab wheel also allows its passengers.
        VehicleSample cab=s;cab.seat=s.root;cab.definition=Value<void*>(s.root,0x14);
        cab.personalWeapon=false;cab.role=VehicleRole::Vehicle;
        DrivingState wheel{};return DrivingWheel(wheel,cab);
    }
    return true;
}
bool BeginDrivingBody(){
    if(!vehicleViewValid||!pairFrame.focused)return false;
    VehicleSample s{};if(!ReadVehicle(s)||!SameVehicle(s,vehicleSample)||s.owner!=Soldier())return false;
    // This pair's camera and private body share the exact same hull sample.
    s.world=vehicleSample.world;
    static VehicleSample checked{};static bool eligible=false;static ULONGLONG attempted=0;
    const auto now=GetTickCount64();
    if(!SameVehicle(s,checked)||(!eligible&&now-attempted>1000)){eligible=SeatedBodyView(s);checked=s;attempted=now;}
    if(s.remoteCamera)return false;
    DrivingState d{};AcquireSRWLockShared(&drivingLock);d=driving;ReleaseSRWLockShared(&drivingLock);
    d.enabled=true; // still show the seated body while X/menu suspends pedals
    const bool steering=Tuning().immersiveDriving&&LiveDriving(d,GetTickCount64())&&d.owner==s.owner;
    const bool handsOnly=!eligible||!Tuning().showVehicleBody;
    if(handsOnly&&(!steering||(!d.control.hands[0].held&&!d.control.hands[1].held)))return false;
    void* owner=s.owner;void* source=Value<void*>(owner,0x38);void* def=Value<void*>(source,0x58);
    void* rig=Value<void*>(owner,0x290);
    if(Value<void*>(owner)!=game+0x4E80F8||Value<void*>(source)!=render+0x221410||
       Value<void*>(def)!=render+0x21C160||!Value<BYTE>(def,0x4C)||!BodyTopology(rig)||
       !Value<void*>(owner,0x28C)||!Value<void*>(owner,0x294))return false;
    const auto geo=Value<std::uintptr_t>(def,0xE0),end=Value<std::uintptr_t>(def,0xE4);
    const auto mat=Value<std::uintptr_t>(def,0xD0),matEnd=Value<std::uintptr_t>(def,0xD4);
    if(!geo||end<geo||end-geo<64||end-geo>1024||!mat||matEnd<mat||matEnd-mat<32||matEnd-mat>512)return false;
    // The existing audited helper retains stance/mode and forceGeometry=false.
    // Its animation cache prevents replaying it separately for the two eyes.
    const int mode=Value<int>(owner,0x2B8);if(mode<0||mode>1)return false;
    void* posed=rig;
    if(Value<int>(owner,0x2A0)!=Value<int>(game,0x5A7428)||Value<int>(owner,0x2A4)!=Value<int>(owner,0x230))
        posed=reinterpret_cast<BodyPose>(game+0x1A6000)(owner,-1);
    if(posed!=rig||Value<int>(owner,0x2B8)!=mode||!Copy(bodyBones,Value<Mat*>(rig,0x10),sizeof(bodyBones))||
       !AttachedVehicleWorld(owner,s,bodyWorld))return false;
    for(const auto& b:bodyBones)if(!Rigid(b))return false;
    // Do not put a floating soldier into an exterior/remote optics camera.
    const Vec eyes=Point(Scale(Point({0,.07304f,.07993f},bodyBones[47]),s.toySize),bodyWorld);
    if(!handsOnly&&Length(Sub(eyes,Position(vehicleBase)))>1.25f*s.toySize)return false;
    if(steering)SeatGripOrientation(d,s);
    Mat palms[2]{};const Mat inverse=Inverse(bodyWorld);
    const auto intoRig=[&](const Mat& world){
        Mat local=Mul(world,inverse);
        SetPosition(local,Scale(Position(local),1.f/s.toySize));
        return local;
    };
    for(int h=0;h<2;++h){
        Mat nativePalm{};if(!BodyPalmPose(bodyBones,h,nativePalm))return false;
        Mat grip{};
        if(steering&&WheelPalm(d,s,h,grip)){
#ifdef BF2VR_ROAD_SEAT_QA
            static void* reported[2]{};
            if(reported[h]!=s.root){
                Mat wheel;AttachedVehicleWorld(d.wheel,s,wheel);
                Mat seatToWheel=Mul(bodyWorld,Inverse(wheel));Mat p=Mul(nativePalm,seatToWheel);
                Vec wrist=Point(Position(bodyBones[h?35:20]),seatToWheel),q=Position(p);
                Log("WHEELQA native %s side=%d wrist=%.3f/%.3f/%.3f palm=%.3f/%.3f/%.3f normal=%.2f/%.2f/%.2f along=%.2f/%.2f/%.2f across=%.2f/%.2f/%.2f",
                    s.name,h,wrist.x,wrist.y,wrist.z,q.x,q.y,q.z,p.m[0][0],p.m[0][1],p.m[0][2],p.m[1][0],p.m[1][1],p.m[1][2],p.m[2][0],p.m[2][1],p.m[2][2]);reported[h]=s.root;
            }
#endif
            palms[h]=intoRig(grip);
        }else if(Config().hands&&pairFrame.hands[h].gripValid){
            palms[h]=intoRig(Compose(customPair?customBase:vehicleBase,reference,pairFrame.hands[h].grip,Config().units*s.toySize));
        }else palms[h]=nativePalm;
    }
    Mat solved[80];BodyArmStats stats{};
    const bool trackedArms=Config().hands&&(!s.personalWeapon||(s.roadWeapon&&InventoryStowed(s.owner)));
    if(trackedArms&&!SolveBodyArms(bodyBones,palms[0],palms[1],intoRig(vehicleBase),solved,stats))return false;
    // Reject a bad seat/body mapping rather than showing metre-long sleeves.
    if(stats.stretch[0]>1.6f||stats.stretch[1]>1.6f)return false;
    if(trackedArms){
        memcpy(bodyBones,solved,sizeof(bodyBones));
    }
    const ToySoldiers::Frame seatFrame{Position(bodyWorld),s.toySize};
    void* instance=BodyMeshFor(def,seatFrame.Mesh(bodyWorld));if(!instance||Value<void*>(instance)!=render+0x221410||Value<int>(instance,0x3C)!=1)return false;
    reinterpret_cast<MeshBones>(render+0x1A8F30)(instance,bodyBones,80);
    bodyOwner=owner;bodySource=source;bodyInstance=instance;bodyReady=bodyDriving=true;bodyUnified=trackedArms;bodyDrivingHandsOnly=handsOnly;
    seatedBodySeat=s.seat;seatedBodyRoot=s.root;
    BodyStatus(s.personalWeapon?"seated body: original passenger weapon arms retained":"seated body: native seat pose and tracked arms");return true;
}
void SubmitDrivingBody(unsigned a,unsigned b,unsigned c){
    if(!eyeActive||scopePass||!bodyReady||!bodyDriving||bodySubmitted||bodyOwner!=Soldier()||!originalSkinPrepare)return;
    if((!Tuning().showVehicleBody&&!bodyDrivingHandsOnly)||!vehicleViewValid||vehicleSample.root!=seatedBodyRoot||
       Value<void*>(Value<void*>(Player(),0x80),4)!=seatedBodySeat)return;
    bodySubmitted=true;const DWORD stale=0xffffffff;
    Copy(static_cast<BYTE*>(bodyInstance)+0x34C,&stale,4);Copy(static_cast<BYTE*>(bodyInstance)+0x350,&stale,4);
    originalSkinPrepare(bodyInstance,a,b,c);bodyRenderConnected=bodyUnified&&ConnectedBodyAvailable();++bodySubmissions;
}
