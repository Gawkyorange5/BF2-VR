// Render-only snapshots. No controller, gameplay soldier or firing transform
// is frozen. The candidate is refreshed before the shot; the shot owns a copy.
struct CinematicBodyPose {
    void* owner=nullptr;void* source=nullptr;void* definition=nullptr;
    Mat world{},ownerWorld{},bones[80]{};
    std::uint64_t generation=0;ULONGLONG tick=0;
    bool valid=false;
} cinematicBodyCandidate,cinematicBodyShot;
struct CinematicRiflePose {
    void* weapon=nullptr;void* source=nullptr;void* definition=nullptr;
    Mat world{},parts[16]{},muzzle{};int count=0,muzzleArt=0;bool valid=false;
} cinematicRifleShot;
bool SniperCinematicWarmRequested();
bool CaptureSniperCinematicPose(void* weapon);
void ClearSniperCinematicPose(){cinematicBodyShot={};cinematicRifleShot={};}
void RememberCinematicBody(void* owner,void* source,void* definition,const Mat& nativeWorld){
    if(!SniperCinematicWarmRequested())return;
    auto& p=cinematicBodyCandidate;p.owner=owner;p.source=source;p.definition=definition;
    p.world=bodyWorld;p.ownerWorld=nativeWorld;memcpy(p.bones,bodyBones,sizeof(p.bones));
    p.generation=referenceGeneration;p.tick=GetTickCount64();p.valid=true;
}
bool BeginCinematicBody(){
    const auto& p=cinematicBodyShot;
    if(!p.valid||!cinematicRifleShot.valid||p.generation!=referenceGeneration||p.owner!=Soldier()||
       !LocalAlive()||Value<void*>(p.owner,0x38)!=p.source||Value<void*>(p.source,0x58)!=p.definition)return false;
    void* instance=BodyMeshFor(p.definition,p.world);
    if(!instance||Value<void*>(instance)!=render+0x221410||Value<int>(instance,0x3C)!=1)return false;
    bodyWorld=p.world;memcpy(bodyBones,p.bones,sizeof(bodyBones));
    reinterpret_cast<MeshBones>(render+0x1A8F30)(instance,bodyBones,80);
    bodyOwner=p.owner;bodySource=p.source;bodyInstance=instance;
    bodyReady=bodyUnified=true;bodyDetailTargets=false;
    return true;
}
