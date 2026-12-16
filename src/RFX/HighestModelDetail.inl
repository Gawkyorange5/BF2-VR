// Select LOD 0 after the native fixed-LOD and frame-cache guards. Native
// geometry pointer/material refresh still runs. Do not use force*MeshLod:
// those commands enumerate objects and permanently lock first-person LODs.
void* highestBundleOriginal=nullptr;void* highestSkinOriginal=nullptr;
bool highestModelsWanted=false,highestModelsEnabled=false,highestModelsFailed=false;
__declspec(naked) void HighestBundle(){
    __asm {
        cmp byte ptr [highestModelsWanted],0
        je nativeChoice
        mov dword ptr [ebp-4],0
    nativeChoice:
        jmp dword ptr [highestBundleOriginal]
    }
}
__declspec(naked) void HighestSkin(){
    __asm {
        cmp byte ptr [highestModelsWanted],0
        je nativeChoice
        xor edx,edx
    nativeChoice:
        jmp dword ptr [highestSkinOriginal]
    }
}
void SyncHighestModels(bool wanted){
    if(wanted==highestModelsEnabled||highestModelsFailed){highestModelsWanted=wanted&&highestModelsEnabled;return;}
    highestModelsWanted=false;
    if(wanted&&!highestBundleOriginal){
        const BYTE bundle[]={0x8B,0x45,0xFC,0x3B,0x87,0x90,0x02,0,0};
        const BYTE skin[]={0x3B,0x56,0x40,0x74,0x33};
        const auto init=MH_Initialize();
        if(!modelDetailProfile||(init!=MH_OK&&init!=MH_ERROR_ALREADY_INITIALIZED)||
           !Match(render+0x105268,bundle,sizeof(bundle))||!Match(render+0x1A7809,skin,sizeof(skin))){
            highestModelsFailed=true;Log("LOD156 highest model profile unavailable; normal model detail retained");return;
        }
        if(MH_CreateHook(render+0x105268,&HighestBundle,&highestBundleOriginal)!=MH_OK||
           MH_CreateHook(render+0x1A7809,&HighestSkin,&highestSkinOriginal)!=MH_OK){
            MH_RemoveHook(render+0x105268);MH_RemoveHook(render+0x1A7809);
            highestBundleOriginal=highestSkinOriginal=nullptr;highestModelsFailed=true;
            Log("LOD156 highest model hook creation failed; normal model detail retained");return;
        }
    }
    const auto a=wanted?MH_QueueEnableHook(render+0x105268):MH_QueueDisableHook(render+0x105268);
    const auto b=wanted?MH_QueueEnableHook(render+0x1A7809):MH_QueueDisableHook(render+0x1A7809);
    const auto status=a==MH_OK&&b==MH_OK?MH_ApplyQueued():MH_ERROR_NOT_CREATED;
    if(status!=MH_OK){
        MH_QueueDisableHook(render+0x105268);MH_QueueDisableHook(render+0x1A7809);MH_ApplyQueued();
        highestModelsEnabled=false;highestModelsFailed=true;
        Log("LOD156 highest model transition failed (%d); normal selection retained",static_cast<int>(status));return;
    }
    highestModelsEnabled=wanted;highestModelsWanted=wanted;
    Log("LOD156 highest model detail=%d; native selector bytes restored when Off",wanted?1:0);
}
