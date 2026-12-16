// r180: BF2's own integrated simulation clock, not the OS/OpenXR clock.
// The native update consumes the entire real delta and accumulates delta *
// percent / 100 (including its integer remainder). Restoring 100 therefore
// resumes normally, without a discontinuity or a backlog of missed time.
using SniperClockUpdate=void(__thiscall*)(void*);
SniperClockUpdate originalSniperClockUpdate=nullptr;
bool sniperClockProfile=false;
std::atomic<ULONGLONG> sniperSlowLease{0};
std::atomic<bool> sniperSlowWasActive{false};
void StopSniperSlowMotion(){sniperSlowLease.store(0);}
int SniperSinglePlayerMode(){
    // BF2's Single Player launcher selects sp1/sp2/sp3 for 16/32/64-player
    // maps (+93725). The HUD's SinglePlayerActive flag only compares sp1;
    // DZB2's live sp2 session therefore reported false. Read the actual
    // server Game mode returned by its verified +448E0 getter (this+4).
    // A remote client or a co-op/conquest server does not qualify.
    void* current=Value<void*>(game,0x59E348);
    if(!current||Value<void*>(current)!=game+0x4A9E38||
       Value<void*>(game,0x4A9E38+0xF0)!=game+0x448E0||!Value<void*>(game,0x633C08))return 0;
    const unsigned length=Value<unsigned>(current,0x18),capacity=Value<unsigned>(current,0x1C);
    if(length!=3||capacity<length||capacity>4096)return 0;
    const char* data=capacity<16?static_cast<const char*>(current)+8:Value<const char*>(current,8);
    char mode[4]{};
    return Copy(mode,data,sizeof(mode))&&mode[0]=='s'&&mode[1]=='p'&&mode[2]>='1'&&mode[2]<='3'&&!mode[3]?mode[2]-'0':0;
}
bool SniperOffline(){return SniperSinglePlayerMode()!=0;}
bool SniperSlowRequested(){
    const auto tick=sniperSlowLease.load(),now=GetTickCount64();
    return sniperClockProfile&&tick&&now>=tick&&now-tick<=150&&!shellCancelled.load();
}
void BeginSniperImpact(bool soldier,ULONGLONG now){
    auto& s=shellFlight;if(s.ending)return;
    s.ending=true;s.endTick=now;s.impactSoldier=soldier;ShellWind::Stop();
    Log("SNIPER183 impact=%s; camera tail=%ums",soldier?"soldier":"scenery/unknown",soldier?500u:80u);
}
int SniperImpactPercent(){
    const auto& s=shellFlight;const auto now=GetTickCount64();
    if(!s.context.infantry||!s.viewed||!s.ending||!s.impactSoldier||!s.endTick||now<s.endTick)return 100;
    // No frozen half-second then abrupt jump: ease continuously from the
    // existing 5% flight to normal over 400 real ms, then allow 100ms normal.
    const float t=std::min(1.f,float(now-s.endTick)/400.f);
    return int(std::round(5.f+95.f*t*t*(3.f-2.f*t)));
}
bool SniperImpactSlow(){return SniperImpactPercent()<100;}
void RefreshSniperSlowMotion(){
    const auto& s=shellFlight;
    if(sniperClockProfile&&s.context.infantry&&s.weak&&(!s.ending||SniperImpactSlow())&&SniperOffline())
        sniperSlowLease.store(GetTickCount64());
    else StopSniperSlowMotion();
}
void __fastcall SniperClockUpdateHook(void* self,void*){
    if(self==Value<void*>(game,0x59E2B8)&&Value<void*>(self)==game+0x492AAC){
#ifdef BF2VR_TOY_CONTACT_QA
        ToyDriveTestTick();
#endif
        const auto settings=Tuning();
        UpdateRoadLifetime();
#ifdef BF2VR_ROAD_SEAT_QA
        RoadSeatTestTick();
#endif
        RefreshToySupports(settings);
        const float preset=settings.toyFootSpeed;
        const float pace=preset!=0.f&&SniperOffline()?ToySoldiers::TravelFactor(LocalToySize(),preset,false):1.f;
        UpdateSharedFootPace(pace);
    }
    // This is called by the game loop, before the simulation tick. Never
    // dereference native flight state on an unrelated worker/keeper thread.
    const bool requested=GetCurrentThreadId()==shellThread&&SniperSlowRequested();
    auto& s=shellFlight;
    // A native deletion may be observed here before the next stereo update.
    // A missed native collision must not fabricate a soldier hit. An unknown
    // deletion gets the same short, normal-speed tail as scenery.
    if(requested&&s.context.infantry&&s.weak&&s.viewed&&!s.ending&&!Value<void*>(s.weak,4)){
        BeginSniperImpact(false,GetTickCount64());
    }
    const bool slow=requested&&Tuning().sniperBulletCamera&&s.context.infantry&&
        ((!s.ending&&Value<void*>(s.weak,4))||SniperImpactSlow())&&ShellSeatLive(s.context)&&LocalAlive()&&!FlatMenuActive()&&
        referenceValid&&s.context.generation==referenceGeneration&&SniperOffline()&&
        self==Value<void*>(game,0x59E2B8)&&Value<void*>(self)==game+0x492AAC&&
        Value<int>(self,8)==100;
    if(!slow&&requested)StopSniperSlowMotion();
    if(slow!=sniperSlowWasActive.exchange(slow))Log("SNIPER180 simulation=%s",slow?"sniper camera speed (single player)":"native speed");
    if(!slow){originalSniperClockUpdate(self);return;}
    // Never leave a persistent rate override. Cancellation needs only to
    // revoke the lease; pause, menus, lost focus and exceptions cannot leave
    // the engine slowed. Native non-default rates are respected.
    // Fixed 5% by request; legacy INI speed values cannot override it.
    const int previous=Value<int>(self,8),percent=s.ending?SniperImpactPercent():5;
    __try{
        Copy(static_cast<BYTE*>(self)+8,&percent,sizeof(percent));
        originalSniperClockUpdate(self);
    }__finally{
        Copy(static_cast<BYTE*>(self)+8,&previous,sizeof(previous));
    }
}
bool InstallSniperClock(){
    const BYTE entry[]={0x55,0x8B,0xEC,0x83,0xEC,0x08};
    const BYTE percent[]={0xC7,0x40,0x08,0x64,0,0,0};
    const BYTE modeGetter[]={0x83,0xC1,0x04,0xE9,0x88,0xBE,0x16,0};
    const BYTE stringAddress[]={0x8B,0xC1,0xC3};
    const BYTE aiGame[]={0x83,0x3D,0x08,0x3C,0xA3,0,0,0x0F,0x95,0xC0};
    const BYTE rateRead[]={0x8B,0x47,0x08,0x56};
    const BYTE scaled[]={0xDD,0x41,0x10,0xC3};
    sniperClockProfile=shellProfile&&Match(game+0x3317A,percent,sizeof(percent))&&
        Match(game+0x448E0,modeGetter,sizeof(modeGetter))&&Match(game+0x1B0770,stringAddress,sizeof(stringAddress))&&
        Match(game+0x18F700,aiGame,sizeof(aiGame))&&
        Match(game+0x330E0,scaled,sizeof(scaled))&&Match(game+0x32FD0,rateRead,sizeof(rateRead))&&
        Value<void*>(game+0x492AAC,0x14)==game+0x330E0&&
        Value<void*>(game+0x492AAC,0x18)==game+0x330F0&&
        Jump(game+0x32FA0,entry,sizeof(entry),(void*)&SniperClockUpdateHook,(void**)&originalSniperClockUpdate);
    Log("SNIPER180 simulation clock profile=%d; single-player only; real-time tracking",sniperClockProfile?1:0);
    return sniperClockProfile;
}
