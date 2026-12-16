// RendDX9 1.5 PostProduction::temporalGlow (+4F550) owns ONE screen-space
// history texture (renderer +7A8), shared by the scope and both eye replays.
// FSQuadDrawer pass 29 (FSBMHighPassFilterFade) outputs blurStrength in alpha:
// source = INVSRCALPHA, destination = SRCALPHA. For a tracked view use alpha 0,
// replacing history with current luminance at FULL strength. Merely clearing
// history with +DC/pass 44 would dim glow by the retained 0.45 blend weight.
// Restore both the native setting and the quad parameter after this call.
// Elapsed time, NV tint/noise/battery and subsequent spatial bloom stay native.
using NativeTemporalGlow=void(__thiscall*)(void*);
NativeTemporalGlow originalTemporalGlow=nullptr;
using NativeQuadParameters=void(__thiscall*)(void*,const void*);
NativeQuadParameters originalQuadParameters=nullptr;

bool RefreshNightVisionHistory(bool inPair,bool trackedView,int view,bool scope,
                              bool currentPostProduction,BYTE tv,void* gradient,BYTE temporal){
    return inPair&&trackedView&&currentPostProduction&&tv==1&&gradient&&temporal==1&&
        ((scope&&view==2)||(!scope&&(view==0||view==1)));
}

void __fastcall TemporalGlowHook(void* self,void*){
    void* quad=nullptr;float savedWeight=0;bool changed=false;float params[20]{};
    if(RefreshNightVisionHistory(pair,eyeActive,activeEye,scopePass,
        self&&self==Value<void*>(render,0x23F7C0),Value<BYTE>(self,0x27),
        Value<void*>(self,0xD0),Value<BYTE>(self,0xD4))){
        quad=Value<void*>(render,0x249978);
        if(originalQuadParameters&&quad&&Read(self,0xD8,savedWeight)&&std::isfinite(savedWeight)&&
           savedWeight>=0&&savedWeight<=1&&Copy(params,static_cast<BYTE*>(quad)+0x14,sizeof(params))){
            const float currentViewOnly=0;
            changed=Copy(static_cast<BYTE*>(self)+0xD8,&currentViewOnly,sizeof(currentViewOnly));
        }
    }
    originalTemporalGlow(self);
    if(changed){
        Copy(static_cast<BYTE*>(self)+0xD8,&savedWeight,sizeof(savedWeight));
        // Native +4F5AD/+4F5C1 copy this setting into the last float of the
        // 80-byte FSQuadDrawer parameter block. Match the ordinary postcondition
        // as well as restoring the setting, without undoing other native state.
        if(Copy(params,static_cast<BYTE*>(quad)+0x14,sizeof(params))){
            params[19]=savedWeight;originalQuadParameters(quad,params);
        }
        static unsigned reports[3]{};
        if(reports[activeEye]<2){++reports[activeEye];Log("NV164 current-view glow replaces shared history view=%d frame=%llu; native tint/spatial bloom retained, weight restored=%.3f",activeEye,pairFrame.id,savedWeight);}
    }
}

bool InstallNightVisionHistory(){
    const BYTE entry[]={0x55,0x8B,0xEC,0x83,0xEC,0x50};
    const BYTE dirtyRead[]={0x80,0xBB,0xDC,0,0,0,0,0x74,0x2B};
    const BYTE seedPass[]={0x6A,0x2C,0xE8,0x5D,0x6C,3,0};
    const BYTE dirtyConsume[]={0xC6,0x83,0xDC,0,0,0,0};
    const BYTE blendPass[]={0x6A,0x1D,0xE8,0xB4,0x6B,3,0};
    const BYTE temporalGate[]={0x80,0xBE,0xD4,0,0,0,0,0xB3,1,0x74,7};
    const BYTE gradientGate[]={0x83,0xBE,0xD0,0,0,0,0,0x8D,0x4D,0xD0,0x74,0x39};
    const BYTE weightRead[]={0x8B,0x83,0xD8,0,0,0,0xB9,0x14,0,0,0};
    const BYTE weightCopy[]={0x89,0x45,0xFC,0xE8,0x97,0x60,3,0};
    const BYTE parameterSetter[]={0x55,0x8B,0xEC,0x56,0x8B,0x75,8,0x8B,0xC1,0x57,0x8D,0x78,0x14,0xB9,0x14,0,0,0,0xF3,0xA5,0x8B,0xC8,0xE8,0x75,0xFF,0xFF,0xFF};
    if(!Match(render+0x4F566,dirtyRead,sizeof(dirtyRead))||
       !Match(render+0x4F58C,seedPass,sizeof(seedPass))||
       !Match(render+0x4F593,dirtyConsume,sizeof(dirtyConsume))||
       !Match(render+0x4F635,blendPass,sizeof(blendPass))||
       !Match(render+0x519D4,temporalGate,sizeof(temporalGate))||
       !Match(render+0x5019C,gradientGate,sizeof(gradientGate))||
       !Match(render+0x4F5A7,weightRead,sizeof(weightRead))||
       !Match(render+0x4F5C1,weightCopy,sizeof(weightCopy))||
       !Match(render+0x85660,parameterSetter,sizeof(parameterSetter)))return false;
    originalQuadParameters=reinterpret_cast<NativeQuadParameters>(render+0x85660);
    return Jump(render+0x4F550,entry,sizeof(entry),reinterpret_cast<void*>(&TemporalGlowHook),
                reinterpret_cast<void**>(&originalTemporalGlow));
}
