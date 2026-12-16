// Overgrowth uses a second, independent LOD policy: whole 3D tree/bush
// instances are replaced by an atlas. StaticMesh LOD zero alone cannot stop
// that replacement. Native C9C30 computes the shared near-distance at +C4
// from camera scale * +F4 * closeDistPercentage(+C8) * viewDistance(+24).
// Both the 3D instance path and atlas update use that SAME distance.
using VegetationViewFunction=void(__thiscall*)(void*,void*);
VegetationViewFunction highestVegetationOriginal=nullptr;
bool highestVegetationWanted=false,highestVegetationEnabled=false,highestVegetationFailed=false;
void __fastcall HighestVegetationView(void* vegetation,void*,void* camera){
    if(!highestVegetationWanted||!vegetation||!camera||
       Value<void*>(render,0x258F38)!=vegetation||Value<void*>(vegetation)!=render+0x219500||
       !Value<void*>(vegetation,0x9C)||!Value<BYTE>(vegetation,0x1C)){
        highestVegetationOriginal(vegetation,camera);return;
    }
    auto* table=Value<BYTE*>(camera);
    auto getScale=Value<float(__thiscall*)(void*)>(table,0x28);
    const double view=Value<float>(vegetation,0x24),cell=Value<float>(vegetation,0x14);
    const double distanceScale=Value<float>(vegetation,0x28),quality=Value<float>(vegetation,0xF4);
    const double cameraScale=getScale?getScale(camera):0;
    const float saved=Value<float>(vegetation,0xC8);
    // Keep the authored visible range, grid size, density and fog unchanged.
    // Cover visible cells, including their boundary margin. Native per-type
    // radius factors are clamped to [0.3,1] at CD965; account for the smallest
    // so small bushes keep their full model too. Cancel camera/FOV scaling
    // here, not in ADS or the actual eye/scope projection.
    const double target=(view+2*cell+1)/(0.3*distanceScale*cameraScale*quality*view);
    if(!(view>0&&view<=65536&&cell>0&&cell<=65536&&distanceScale>0&&quality>0&&cameraScale>0&&
         std::isfinite(target)&&target>saved&&target<=16000000&&std::isfinite(saved)&&saved>=0)){
        highestVegetationOriginal(vegetation,camera);return;
    }
    auto* field=reinterpret_cast<float*>(static_cast<BYTE*>(vegetation)+0xC8);
    struct Restore {float* field;float saved;~Restore(){*field=saved;}} restore{field,saved};
    *field=static_cast<float>(target);
    highestVegetationOriginal(vegetation,camera);
    // Restore map configuration, leaving native +C4 and native cell lists
    // coherent for this view. Off uses the original update to restore both.
}
void SyncHighestVegetation(bool wanted){
    if(wanted==highestVegetationEnabled||highestVegetationFailed){highestVegetationWanted=wanted&&highestVegetationEnabled;return;}
    highestVegetationWanted=false;
    if(wanted&&!highestVegetationOriginal){
        const BYTE entry[]={0x83,0xEC,8,0x56,0x8B,0xF1,0x83,0xBE,0x9C,0,0,0,0};
        const BYTE calculation[]={0xD8,0x8E,0xC8,0,0,0,0xD8,0x4E,0x24,0xD9,0x9E,0xC4,0,0,0};
        const BYTE meshRange[]={0xD8,0x8B,0xC4,0,0,0};
        const BYTE atlasRange[]={0xD8,0x8B,0xC4,0,0,0,0xD8,0x4B,0x28};
        const BYTE typeClamp[]={0x68,0,0,0x80,0x3F,0x68,0x9A,0x99,0x99,0x3E};
        if(!Match(render+0xC9C30,entry,sizeof(entry))||!Match(render+0xC9C7E,calculation,sizeof(calculation))||
           !Match(render+0xCAF15,meshRange,sizeof(meshRange))||!Match(render+0xCB912,atlasRange,sizeof(atlasRange))||
           !Match(render+0xCD965,typeClamp,sizeof(typeClamp))||
           MH_CreateHook(render+0xC9C30,&HighestVegetationView,reinterpret_cast<void**>(&highestVegetationOriginal))!=MH_OK){
            highestVegetationFailed=true;Log("LOD158 vegetation profile unavailable; native vegetation retained");return;
        }
    }
    const auto status=wanted?MH_EnableHook(render+0xC9C30):MH_DisableHook(render+0xC9C30);
    if(status!=MH_OK){highestVegetationFailed=true;Log("LOD158 vegetation transition failed (%d); native policy retained",static_cast<int>(status));return;}
    highestVegetationEnabled=wanted;highestVegetationWanted=wanted;
    Log("LOD158 full-model vegetation=%d; native mesh/atlas selection shared, authored visible range retained",wanted?1:0);
}
