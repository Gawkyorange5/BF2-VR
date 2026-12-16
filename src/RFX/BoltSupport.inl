// Input-time ownership transfer only. The common pose solver then follows the
// captured native support grip in every consumer (1P, body, scope and firing).
// reloadLock owns this state; never hold it while taking fireLock.
void EndBoltSupportLocked(){
    if(reload.handleRight){
        if(reload.phase==ReloadPhase::HandlePull){
            reload.handleGripValid=false;ReloadStep(ReloadPhase::HandleReady);
        }
        reload.handleRight=false;
    }
    reload.leftCarry=reload.rightBoltArmed=false;reload.lastGrab=true;
}
void ResetBoltSupport(){
    AcquireSRWLockExclusive(&reloadLock);
    if(reload.leftCarry)EndBoltSupportLocked();
    ReleaseSRWLockExclusive(&reloadLock);
}
// 0 ordinary carry, 1 held by left, 2 re-grabbed by right, 3 released by left.
int UpdateBoltSupport(const Runtime::Frame& f,void* owner,void* identity,bool allowed,
                      bool grip,bool pressed,bool released){
    FireFrame pose{};
    if(pressed||released){AcquireSRWLockShared(&fireLock);pose=fire;ReleaseSRWLockShared(&fireLock);}
    AcquireSRWLockExclusive(&reloadLock);
    const auto now=GetTickCount64();const bool active=reload.leftCarry;
    const bool eligible=allowed&&ManualBolt()&&reload.restValid&&ReloadOwned(now)&&
        !reloadInput.bypass&&now>=reload.bypassUntil&&reload.owner==owner&&
        f.origin==reload.origin&&f.hands[0].gripValid&&f.hands[0].aimValid&&
        f.hands[1].gripValid&&f.hands[1].aimValid&&f.hands[0].squeeze>.35f;
    int result=0;
    if(active&&!eligible){EndBoltSupportLocked();result=3;}
    else if(active){
        result=1;
        if(pressed&&pose.owner==owner&&pose.identity==identity&&pose.weapon==reload.weapon&&
           pose.origin==f.origin&&now>=pose.tick&&now-pose.tick<150&&pose.frame<=f.id&&f.id-pose.frame<=2){
            Mat right=f.hands[1].grip;SetPosition(right,Scale(Position(right),Config().units));
            right=Mul(pose.rightPalm,Mul(right,pose.trackingBase));
            const Mat desired=Mul(pose.gripBinding.right,pose.trackedWeapon);
            if(Rigid(right)&&Rigid(desired)&&Length(Sub(Position(right),Position(desired)))<.14f){
                EndBoltSupportLocked();reload.rightFireRelease=true;result=2;
                Log("BOLT162 right firing grip reacquired weapon=%s",reload.profile->name);
            }
        }
    }else if(eligible&&released&&
        (reload.phase==ReloadPhase::Idle||reload.phase==ReloadPhase::HandleReady)&&
        pose.owner==owner&&pose.identity==identity&&pose.weapon==reload.weapon&&pose.rig==reload.rig&&
        pose.supporting&&!pose.emptyHands&&pose.contactKind==0&&pose.gripBinding.leftReady&&
        pose.origin==f.origin&&pose.frame<=f.id&&f.id-pose.frame<=2&&now>=pose.tick&&now-pose.tick<150&&
        Rigid(pose.weaponFromLeft)){
        reload.weaponFromLeft=pose.weaponFromLeft;reload.leftCarry=true;
        reload.rightBoltArmed=f.hands[1].trigger<.40f;reload.lastGrab=false;
        result=1;Log("BOLT162 support hand holds weapon=%s; right trigger operates bolt",reload.profile->name);
    }
    ReleaseSRWLockExclusive(&reloadLock);return result;
}
