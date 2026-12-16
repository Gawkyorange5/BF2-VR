// Observe (never modify) the game's fixed-step accumulator. Its current
// fractional time stays smooth even when 10% game speed yields only three
// new M24 positions each real second. QPC/OpenXR and gameplay stay native.
using SniperStepUpdate=int(__thiscall*)(void*,double);
SniperStepUpdate originalSniperStepUpdate=nullptr;
bool sniperMotionProfile=false;
struct SniperPhase {
    std::uint64_t serial=0;
    float step=0,fraction=0;
    ULONGLONG wall=0;
    DWORD thread=0;
    bool valid=false;
} sniperPhase;
using SniperWorldQuery=bool(__fastcall*)(const Vec*,const Vec*,void*,void**,unsigned,unsigned,bool,Vec*);
SniperWorldQuery sniperWorldQuery=nullptr;
bool SniperContactSegment(Vec start,Vec end,void* projectile,Vec& hit){
    if(!inventoryWorldProfile||!sniperWorldQuery)return false;
    const Vec direction=Unit(Sub(end,start));void* ignore=projectile;
    __try{
        for(unsigned attempt=0;attempt<4;++attempt){
            void* object=nullptr;
            // Native +31B300's boolean is ignoreSoldiers. Gear/camera rays
            // pass true; a bullet's predicted path must pass false instead.
            if(!sniperWorldQuery(&start,&end,ignore,&object,0,0,false,&hit))return false;
            if(!std::isfinite(hit.x+hit.y+hit.z)||Length(Sub(hit,start))>Length(Sub(end,start))+.1f)return false;
            // The native query already filters the ignored object's root.
            const bool own=object==projectile||ShellOwnTracer(object,projectile)||
                object==shellFlight.context.owner||(object&&Value<void*>(object,0x28)==shellFlight.context.owner);
            if(!own)return true;
            start=Add(hit,Scale(direction,.03f));ignore=object;
            if(Dot(Sub(end,start),direction)<=0)return false;
        }
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
    return false;
}
int __fastcall SniperStepUpdateHook(void* self,void*,double time){
    const bool mainLoop=_ReturnAddress()==game+0xCCBB;
    const int ticks=originalSniperStepUpdate(self,time);
    if(mainLoop){
        const float step=Value<float>(self);
        const double remainder=time-Value<double>(self,8);
        sniperPhase.valid=std::isfinite(step)&&step>=.01f&&step<=.05f&&
            std::isfinite(remainder)&&remainder>=-.00001&&remainder<=double(step)+.00001&&ticks>=0&&ticks<=8;
        if(sniperPhase.valid){
            sniperPhase.serial+=unsigned(ticks);
            sniperPhase.step=step;
            sniperPhase.fraction=float(std::max(0.,std::min(1.,remainder/step)));
        }
        sniperPhase.wall=GetTickCount64();sniperPhase.thread=GetCurrentThreadId();
    }
    return ticks;
}
Vec SmoothSniperFlight(void* object,Vec physical,Vec nativeVisual){
    auto& s=shellFlight;const auto now=GetTickCount64();
    if(!s.context.infantry||!sniperMotionProfile||!SniperOffline()||!sniperPhase.valid||sniperPhase.thread!=GetCurrentThreadId()||
       now<sniperPhase.wall||now-sniperPhase.wall>150){s.motion={};s.contact={};return nativeVisual;}
    Vec displayed=SniperMotion::Sample(s.motion,physical,s.launchVelocity,sniperPhase.serial,sniperPhase.step,sniperPhase.fraction);
    // Presentation cannot run through nearby geometry while awaiting the
    // next native collision step. This is only a visual stop: it does not
    // damage anything, end the native shot or synthesize an impact sound.
    auto& contact=s.contact;
    if(contact.active){
        const Vec offset=Sub(physical,contact.point);
        const float ahead=Dot(offset,contact.direction);
        const float side=Length(Sub(offset,Scale(contact.direction,ahead)));
        // A native continuation/penetration or a changed path may resume.
        // Starting the next ray inside the hit body must not re-launch the
        // predicted bullet through it while native deletion is pending.
        const bool continued=sniperPhase.serial!=contact.tick&&
            (ahead>.10f||side>.25f||Dot(Sub(physical,contact.from),contact.direction)<-.25f);
        if(continued)contact={};else displayed=contact.point;
    }
    Vec hit{};
    if(!contact.active&&Length(Sub(displayed,physical))>.001f&&SniperContactSegment(physical,displayed,object,hit)){
        const Vec delta=Sub(hit,physical);const float distance=Length(delta);
        displayed=distance>.015f?Add(hit,Scale(Unit(delta),-.015f)):physical;
        contact.point=displayed;contact.from=physical;contact.direction=Unit(Sub(hit,physical));
        contact.tick=sniperPhase.serial;contact.active=true;
        Log("SNIPER182 visual contact held %.3fm ahead; awaiting native hit or continuation",distance);
    }
    // Native linked tracer and fallback bullet share this exact render pose
    // with the camera. Shift only the private palette, restored after draw.
    if(shellVisual.mesh){
        const Vec shift=Sub(displayed,nativeVisual);
        for(unsigned i=0;i<shellVisual.count;++i)SetPosition(shellVisual.matrices[i],Add(Position(shellVisual.matrices[i]),shift));
    }
    if(!s.motionReported){
        s.motionReported=true;Log("SNIPER181 smooth flight step=%.6f fraction=%.3f physics-to-view=%.3f; native collisions retained",sniperPhase.step,sniperPhase.fraction,Length(Sub(displayed,physical)));
    }
    return displayed;
}
bool InstallSniperMotion(){
    const BYTE entry[]={0x55,0x8B,0xEC,0x83,0xEC,0x08};
    const BYTE caller[]={0xE8,0x05,0x75,0x29,0};
    const BYTE stepTime[]={0xDB,0x45,0x0C,0xD8,0x09,0xDC,0x41,0x08,0xDD,0x51,0x08};
    const BYTE tail[]={0xDD,0xD8,0x8B,0xC2,0x8B,0xE5,0x5D,0xC2,0x08,0};
    const BYTE query[]={0x55,0x8B,0xEC,0x83,0xEC,0x38,0x53,0x56,0x57};
    const BYTE soldierFilter[]={0x80,0x7F,0x0C,0,0x74,0x10,0x8B,0x4E,0x14,0x8B,0x01,0xFF,0x50,0x10,0x3B,0x05,0x40,0xC2,0x91,0,0x74,0x51};
    sniperMotionProfile=sniperClockProfile&&Match(game+0xCCB6,caller,sizeof(caller))&&
        Match(game+0x31B300,query,sizeof(query))&&Match(game+0x31AF8A,soldierFilter,sizeof(soldierFilter))&&
        Match(game+0x2A422F,stepTime,sizeof(stepTime))&&Match(game+0x2A425C,tail,sizeof(tail))&&
        Jump(game+0x2A41C0,entry,sizeof(entry),(void*)&SniperStepUpdateHook,(void**)&originalSniperStepUpdate);
    sniperWorldQuery=sniperMotionProfile?reinterpret_cast<SniperWorldQuery>(game+0x31B300):nullptr;
    Log("SNIPER182 forward contact query=%d includes soldiers; native gameplay untouched",sniperMotionProfile?1:0);
    Log("SNIPER181 fractional-step presentation profile=%d; shared camera/bullet/tracer; no physics edits",sniperMotionProfile?1:0);
    return sniperMotionProfile;
}
