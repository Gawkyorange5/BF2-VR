// RendDX9 1.5: Renderer.globalBundleMeshLodDistanceScale (+8B4) and
// Renderer.globalSkinnedMeshLodDistanceScale (+8B8). Native console setters
// write these floats directly. The distance selectors multiply thresholds by
// them; explicit 1P/seat LODs bypass those selectors. Never call force*MeshLod:
// those commands also lock explicit mesh LODs, including first-person models.
bool modelDetailProfile=false;
bool sceneryDetailProfile=false;
#include "HighestModelDetail.inl"
#include "HighestSceneryDetail.inl"
bool InstallModelDetailProfile(){
    const BYTE bundleGet[]={0x8B,0x91,0xB4,0x08,0,0,0x89,0x10,0xC3};
    const BYTE skinGet[]={0x8B,0x91,0xB8,0x08,0,0,0x89,0x10,0xC3};
    const BYTE bundleSet[]={0xD9,0x99,0xB4,0x08,0,0,0x33,0xC0,0xC3};
    const BYTE skinSet[]={0xD9,0x99,0xB8,0x08,0,0,0x33,0xC0,0xC3};
    const BYTE bundleScale[]={0xD8,0x8E,0xB4,0x08,0,0};
    const BYTE skinScale[]={0xD8,0x8B,0xB8,0x08,0,0};
    const BYTE bundleFixed[]={0x80,0xBF,0xDE,0x02,0,0,0,0x0F,0x85};
    const BYTE skinFixed[]={0x80,0x7E,0x44,0,0x89,0x86,0x50,0x03,0,0,0x0F,0x85};
    modelDetailProfile=Match(render+0x5AECA,bundleGet,sizeof(bundleGet))&&Match(render+0x5B06A,skinGet,sizeof(skinGet))&&
        Match(render+0x5AEEA,bundleSet,sizeof(bundleSet))&&Match(render+0x5B08A,skinSet,sizeof(skinSet))&&
        Match(render+0x105199,bundleScale,sizeof(bundleScale))&&Match(render+0x1A7749,skinScale,sizeof(skinScale))&&
        Match(render+0x1050E0,bundleFixed,sizeof(bundleFixed))&&Match(render+0x1A7680,skinFixed,sizeof(skinFixed));
    Log("LOD155 native model-distance profile=%d; optional override defaults OFF; explicit weapon/seat LODs retained",modelDetailProfile?1:0);
    const BYTE staticGet[]={0x8B,0x91,0xB0,0x08,0,0,0x89,0x10,0xC3};
    const BYTE staticSet[]={0xD9,0x99,0xB0,0x08,0,0,0x33,0xC0,0xC3};
    const BYTE staticScale[]={0xD9,0x80,0xB0,0x08,0,0,0xD8,0x88,0x4C,0x08,0,0};
    const BYTE terrainOwner[]={0x8B,0x80,0xBC,0x03,0,0,0xC3};
    const BYTE terrainScale[]={0xDA,0x4E,0x18,0x8B,0x4E,0x14};
    const BYTE terrainRefresh[]={0x39,0x46,0x1C,0x89,0x06,0x74,0x0F,0x8B,0x46,0x04,0xC6,0x80,0x1C,0x04,0,0,1};
    sceneryDetailProfile=Match(render+0x5AD2A,staticGet,sizeof(staticGet))&&Match(render+0x5AD4A,staticSet,sizeof(staticSet))&&
        Match(render+0xFCDBB,staticScale,sizeof(staticScale))&&Match(render+0xFE71C,staticScale,sizeof(staticScale))&&
        Match(render+0xB14E8,terrainOwner,sizeof(terrainOwner))&&Match(render+0xE778E,terrainScale,sizeof(terrainScale))&&
        Match(render+0xE77C0,terrainRefresh,sizeof(terrainRefresh));
    Log("LOD155 native scenery-distance profile=%d; static meshes plus terrain geometry/morph distance; defaults OFF",sceneryDetailProfile?1:0);
    return modelDetailProfile;
}
bool DrawWithModelDetail(void* self,unsigned a,unsigned b,unsigned c){
    // Called only when enabled, at the existing serialized scene entry. The
    // override covers the eye/scope replays and is gone before native returns.
    static thread_local bool active=false;
    if(active)return CleanVR::DrawScene(originalScene,self,a,b,c);
    if(Value<void*>(self)!=render+0x1E0468||Value<void*>(render,0x23D098)!=self)
        return CleanVR::DrawScene(originalScene,self,a,b,c);
    struct SceneGuard {bool& flag;SceneGuard(bool& f):flag(f){flag=true;}~SceneGuard(){flag=false;}} guard(active);
    auto* fields=reinterpret_cast<float*>(static_cast<BYTE*>(self)+0x8B4);
    const auto p=ModelDetail::Requested();
    HighestStaticScope highestStatic(p.highestScenery&&highestSceneryEnabled&&highestSceneryWanted);
    ModelDetail::Override detail(fields,modelDetailProfile&&p.enabled,p.distance);
    int* terrainDistance=nullptr;
    if(sceneryDetailProfile&&p.scenery&&p.sceneryDistance>1.f){
        auto* terrain=Value<BYTE*>(render,0x24B930);
        auto* culler=Value<BYTE*>(terrain,0x3BC);
        // Native constructor-owned culler; null in menus/loading. Never cache
        // this pointer across scenes/maps and never change a locked culler.
        if(terrain&&culler&&Value<void*>(culler,4)==terrain&&Value<BYTE>(culler,0x70)==1&&
           Value<int>(culler,0x14)>0&&Value<int>(culler,0x18)>=Value<int>(culler,0x14)&&Value<int>(culler,0x18)<=1000)
            terrainDistance=reinterpret_cast<int*>(culler+0x18);
    }
    ModelDetail::SceneryOverride scenery(reinterpret_cast<float*>(static_cast<BYTE*>(self)+0x8B0),terrainDistance,
        sceneryDetailProfile&&p.scenery,p.sceneryDistance);
    return CleanVR::DrawScene(originalScene,self,a,b,c);
}
