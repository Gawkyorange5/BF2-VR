bool CaptureSniperCinematicPose(void* weapon){
    ClearSniperCinematicPose();
    const auto now=GetTickCount64();const auto& candidate=cinematicBodyCandidate;
    if(!bodyProfile||!gearProfile||!candidate.valid||candidate.owner!=Soldier()||
       candidate.generation!=referenceGeneration||now<candidate.tick||now-candidate.tick>150||
       Value<void*>(candidate.owner,0x38)!=candidate.source||Value<void*>(candidate.source,0x58)!=candidate.definition)return false;
    FireFrame shot{};AcquireSRWLockShared(&fireLock);shot=fire;ReleaseSRWLockShared(&fireLock);
    if(shot.owner!=candidate.owner||shot.weapon!=weapon||shot.emptyHands||!shot.palmsValid||
       shot.identity!=Value<void*>(Player(),0xCC)||shot.origin!=pairFrame.origin||now<shot.tick||now-shot.tick>150||
       Value<void*>(shot.owner,0x288)!=shot.rig||Value<int>(shot.owner,0x1E0)!=shot.slot||Value<void*>(weapon,0x28)!=shot.owner||
       InventoryItem(shot.owner,Value<int>(shot.owner,0x1E0))!=weapon)return false;
    void* source=Value<void*>(weapon,0x38);int sub=0,parts=0;
    if(Value<void*>(source)!=render+0x21B350||!BundleLayout(Value<void*>(source,0x258),sub,parts)||parts>16)return false;
    Mat nativeWorld{},firing[70]{};
    if(!Read(shot.owner,0x88,nativeWorld)||!Rigid(nativeWorld)||
       !Copy(firing,Value<Mat*>(shot.rig,0x10),sizeof(firing)))return false;
    if(!Rigid(firing[7])||!Rigid(firing[33])||!Rigid(shot.leftPalm)||!Rigid(shot.rightPalm))return false;
    for(int i=0;i<parts;++i)if(!Rigid(firing[54+i]))return false;
    auto body=candidate;
    // Carry the last complete torso/head pose to the exact firing location,
    // then fit its arms to the actual solved firing wrists, not new tracking.
    body.world=Mul(candidate.world,Mul(Inverse(candidate.ownerWorld),nativeWorld));
    const Mat intoBody=Mul(nativeWorld,Inverse(body.world));
    const Mat left=Mul(Mul(Inverse(shot.leftPalm),firing[7]),intoBody);
    const Mat right=Mul(Mul(Inverse(shot.rightPalm),firing[33]),intoBody);
    Mat solved[80]{};BodyArmStats stats{};
    if(!SolveBodyArms(body.bones,left,right,Mul(TrackingBase(views[0].source),Inverse(body.world)),solved,stats))return false;
    memcpy(body.bones,solved,sizeof(body.bones));
    auto& rifle=cinematicRifleShot;rifle.weapon=weapon;rifle.source=source;rifle.definition=Value<void*>(source,0x258);
    rifle.count=parts;rifle.world=Mul(firing[54],nativeWorld);
    for(int i=0;i<parts;++i)rifle.parts[i]=Mul(firing[54+i],nativeWorld);
    CaptureCinematicMuzzle(weapon,rifle);
    rifle.valid=true;cinematicBodyShot=body;
    Log("SNIPER189 firing pose captured: full head/body and rifle parts=%d; controller motion remains live",parts);
    return true;
}
