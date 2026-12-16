// The opaque surrounds are native BundledMesh materials, not HUD pictures.
// Only an exact, currently occupied first-person instance can be replaced.
struct MountedMaterial {unsigned vertices,triangles;};
struct MountedProfile {const char* name;unsigned art,count,mask;bool stationary;MountedMaterial materials[16];};
const MountedProfile mountedProfiles[]={
#include "MountedSightProfiles.inl"
};
const MountedProfile* mountedProfile=nullptr;
void* mountedSource=nullptr;void* mountedMaterials[16]{};bool mountedReady=false;
unsigned mountedEyeMask=0;
bool MountedMaterialMatches(void* material,const MountedMaterial& expected){
    // BundledMesh uses its own render-material layout. The soldier SkinnedMesh
    // class at +21BFC0 has different fields and rejected every live sight in
    // r193. Verified native getters +EDC30/+EDC40/+EDC50 and live Stinger data.
    return Value<void*>(material)==render+0x21A6CC&&Value<unsigned>(material,0x174)==D3DPT_TRIANGLELIST&&
        Value<unsigned>(material,0x170)==expected.vertices&&Value<unsigned>(material,0x16C)==expected.triangles;
}
void MountedSightStatus(const char* status,void* source,const MountedProfile* profile=nullptr,unsigned count=0){
    static void* lastRoot=nullptr;static const char* lastStatus=nullptr;static ULONGLONG last=0;
    const auto now=GetTickCount64();
    if(lastRoot==vehicleSample.root&&lastStatus==status&&now-last<30000)return;
    lastRoot=vehicleSample.root;lastStatus=status;last=now;
    Log("SIGHT194 candidate=%s status=%s root=%p source=%p type=%p geometry=%u lod=%u materials=%u expected=%u mod=%d",
        profile?profile->name:"unmapped",status,vehicleSample.root,source,Value<void*>(source),
        Value<unsigned>(source,0x28C),Value<unsigned>(source,0x290),count,profile?profile->count:0,NativeOpticMod());
}
unsigned PrepareMountedSightCandidate(){
    mountedReady=false;mountedProfile=nullptr;mountedSource=nullptr;mountedEyeMask=0;
    memset(mountedMaterials,0,sizeof(mountedMaterials));
    if(!pair||!vehicleViewValid||shellPairActive||helmet.active||!bodyProfile||
       !AimedSeat(vehicleSample.role)||vehicleSample.aircraft||vehicleSample.remoteCamera||
       !LocalAlive()||FlatMenuActive())return 0;
    void* source=Value<void*>(vehicleSample.root,0x38);
    if(Value<void*>(source)!=render+0x21B350||Value<unsigned>(source,0x28C)!=0){MountedSightStatus("not-first-person-bundle",source);return 0;}
    char name[80]{};if(!VehicleTemplateName(Value<void*>(vehicleSample.root,0x14),name))return 0;
    const MountedProfile* profile=nullptr;
    for(const auto& p:mountedProfiles)if(!strcmp(name,p.name)){profile=&p;break;}
    // DZB2's no-exit stationary clone uses the same verified Stinger mesh.
    if(!profile&&!strcmp(name,"usaas_stinger_no_exit"))
        for(const auto& p:mountedProfiles)if(!strcmp(p.name,"usaas_stinger")){profile=&p;break;}
    if(!profile){MountedSightStatus("unmapped-model",source);return 0;}
    // DZB2 tanks/APCs use exterior cameras. The user explicitly wants those
    // views preserved, even when their archives contain stock cockpit meshes.
    if(NativeOpticMod()==2&&!profile->stationary){MountedSightStatus("DZB2-vehicle-excluded",source,profile);return 0;}
    void* list=Value<void*>(source,0x288);
    const auto first=Value<std::uintptr_t>(list,4),end=Value<std::uintptr_t>(list,8);
    if(!first||end<first||end-first!=profile->count*4){MountedSightStatus("material-count-rejected",source,profile,end>=first?unsigned((end-first)/4):0);return 0;}
    void* materials[16]{};
    if(!Copy(materials,reinterpret_cast<void*>(first),profile->count*4))return 0;
    for(unsigned i=0;i<profile->count;++i)if(!MountedMaterialMatches(materials[i],profile->materials[i])){MountedSightStatus("material-layout-rejected",source,profile,i);return 0;}
    memcpy(mountedMaterials,materials,sizeof(materials));mountedSource=source;mountedProfile=profile;
    MountedSightStatus("verified-awaiting-GPU",source,profile,profile->count);
    return profile->art;
}
bool SkipMountedSight(void* packet){
    if(!mountedReady||!mountedProfile||!eyeActive||scopePass||shellPairActive||!vehicleViewValid||
       Value<void*>(vehicleSample.root,0x38)!=mountedSource||Value<unsigned>(mountedSource,0x28C)!=0||
       Value<void*>(packet,0x118)!=static_cast<BYTE*>(mountedSource)+0x34)return false;
    void* material=Value<void*>(packet);
    for(unsigned i=0;i<mountedProfile->count;++i)
        if((mountedProfile->mask&(1u<<i))&&material==mountedMaterials[i]&&MountedMaterialMatches(material,mountedProfile->materials[i])){
            mountedEyeMask|=1u<<i;
            static unsigned reports=0;if(reports++<12)Log("SIGHT194 native surround separated model=%s material=%u eye=%d; aiming HUD unchanged",mountedProfile->name,i,activeEye);
            return true;
        }
    return false;
}
