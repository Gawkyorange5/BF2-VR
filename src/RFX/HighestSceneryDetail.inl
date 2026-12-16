using TerrainViewFunction=void(__thiscall*)(void*);
TerrainViewFunction highestTerrainOriginal=nullptr;
bool highestSceneryWanted=false,highestSceneryEnabled=false,highestSceneryFailed=false;
void __fastcall HighestTerrainView(void* culler,void*){
    if(!highestSceneryWanted||!culler){highestTerrainOriginal(culler);return;}
    auto* terrain=Value<BYTE*>(render,0x24B930);
    auto* root=Value<BYTE*>(culler,8);
    if(!terrain||Value<void*>(terrain,0x3BC)!=culler||Value<void*>(culler,4)!=terrain||!root||Value<BYTE>(culler,0x70)!=1){highestTerrainOriginal(culler);return;}
    auto* manager=Value<void*>(render,0x23B970);auto* table=Value<BYTE*>(manager);
    auto getCamera=Value<void*(__thiscall*)(void*)>(table,0x48);
    if(!getCamera){highestTerrainOriginal(culler);return;}
    auto* camera=getCamera(manager);table=Value<BYTE*>(camera);
    auto getScale=Value<float(__thiscall*)(void*)>(table,0x28);
    auto getWorld=Value<void*(__thiscall*)(void*)>(table,0x64);
    auto* world=getWorld?getWorld(camera):nullptr;
    const int target=getScale&&world?ModelDetail::FullTerrainDistance(Value<float>(root,0x50),Value<float>(root,0x58),
        Value<float>(root,0x5C),Value<float>(root,0x64),Value<float>(world,0x30),Value<float>(world,0x38),
        Value<float>(terrain,0x2E0),getScale(camera),Value<float>(culler,0x20)):0;
    if(!target){highestTerrainOriginal(culler);return;}
    auto* native=reinterpret_cast<int*>(static_cast<BYTE*>(culler)+0x18);
    const int saved=*native;
    struct Restore {int* p;int old;~Restore(){*p=old;}} restore{native,saved};
    *native=target>saved?target:saved;
    highestTerrainOriginal(culler);
}
void SyncHighestTerrainScenery(bool wanted){
    if(wanted==highestSceneryEnabled||highestSceneryFailed){highestSceneryWanted=wanted&&highestSceneryEnabled;return;}
    highestSceneryWanted=false;
    if(wanted&&!highestTerrainOriginal){
        const BYTE prologue[]={0x83,0xEC,0x0C,0x56,0x57,0x8B,0xF1};
        const BYTE noLods[]={0x80,0xB9,0x94,0,0,0,0};
        const auto init=MH_Initialize();
        if(!sceneryDetailProfile||(init!=MH_OK&&init!=MH_ERROR_ALREADY_INITIALIZED)||
           !Match(render+0xE7750,prologue,sizeof(prologue))||!Match(render+0xFCE5A,noLods,sizeof(noLods))||!Match(render+0xFE7BE,noLods,sizeof(noLods))||
           MH_CreateHook(render+0xE7750,&HighestTerrainView,reinterpret_cast<void**>(&highestTerrainOriginal))!=MH_OK){
            highestSceneryFailed=true;Log("LOD156 highest scenery profile unavailable; normal detail retained");return;
        }
    }
    const auto status=wanted?MH_EnableHook(render+0xE7750):MH_DisableHook(render+0xE7750);
    if(status!=MH_OK){highestSceneryFailed=true;Log("LOD156 highest scenery transition failed (%d); normal detail retained",static_cast<int>(status));return;}
    highestSceneryEnabled=wanted;highestSceneryWanted=wanted;
    Log("LOD156 highest scenery detail=%d; native terrain selection and morph cache retained",wanted?1:0);
}
#include "HighestVegetationDetail.inl"
void SyncHighestScenery(bool wanted){
    SyncHighestTerrainScenery(wanted);
    SyncHighestVegetation(wanted&&highestSceneryEnabled);
}
struct HighestStaticScope {
    BYTE* field=nullptr;BYTE old=0;
    explicit HighestStaticScope(bool enabled){if(!enabled)return;
        auto* manager=Value<BYTE*>(render,0x24B8F8);BYTE value=Value<BYTE>(manager,0x94);
        if(manager&&value<=1){field=manager+0x94;old=value;*field=1;}}
    ~HighestStaticScope(){if(field)*field=old;}
};
