#include "VrSettings.h"
#include "ModelDetail.h"
#include "AtmosphereLibrary.h"
#include <cstdio>
#include <cstdarg>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <shellapi.h>
#include <algorithm>
namespace CleanVR {
namespace {
#include "ToyProfile.inl"
}
float ToyProfileScale(const char* name){return InstalledToyProfile().Find(name);}
const wchar_t* ToyModPath(){
    static wchar_t selected[MAX_PATH]{};
    static const bool parsed=[](){
        int argc=0;wchar_t** args=CommandLineToArgvW(GetCommandLineW(),&argc);
        if(!args)return false;
        for(int i=1;i+1<argc;++i)if(!_wcsicmp(args[i],L"+modPath")){
            wchar_t full[MAX_PATH]{};wchar_t* leaf=nullptr;
            const DWORD n=GetFullPathNameW(args[++i],MAX_PATH,full,&leaf);
            if(n&&n<MAX_PATH&&leaf&&!_wcsicmp(leaf,L"bf2_toy_soldiers"))wcscpy_s(selected,full);
        }
        LocalFree(args);return true;
    }();
    return parsed?selected:L"";
}
const char* ToyOnFootKey(){return *ToyModPath()?"profile_on_foot_scale":"on_foot_scale";}
const char* GamePath(){static char path[MAX_PATH]={};if(!path[0]){GetModuleFileNameA(nullptr,path,MAX_PATH);char* end=strrchr(path,'\\');if(end)end[1]=0;}return path;}
const Settings& Config(){
    static Settings s;static bool loaded=false;if(loaded)return s;loaded=true;
    char path[MAX_PATH];sprintf_s(path,"%svr_stereo.ini",GamePath());
    s.enabled=GetPrivateProfileIntA("openxr","enable",1,path)!=0;s.srgb=GetPrivateProfileIntA("openxr","srgb",1,path)!=0;s.hands=GetPrivateProfileIntA("hands","enable",1,path)!=0;
    s.reloadSounds=GetPrivateProfileIntA("reload","sounds",1,path)!=0;
    s.chargingHandle=(int)GetPrivateProfileIntA("reload","charging_handle",1,path);
    if(s.chargingHandle<0||s.chargingHandle>2)s.chargingHandle=1;
    const auto number=[&](const char* section,const char* key,float def,float lo,float hi){char d[32],b[32];sprintf_s(d,"%.4f",def);GetPrivateProfileStringA(section,key,d,b,32,path);float f=(float)atof(b);return std::isfinite(f)&&f>=lo&&f<=hi?f:def;};
    s.reloadSoundVolume=number("reload","sound_volume",1.f,0.f,2.f);
    s.scale=number("cinema","scale",.62f,.1f,2.f);s.distance=number("cinema","distance",2.15f,.5f,6.f);s.pointerLift=number("cinema","pointer_lift",.12f,-.35f,.35f);
    s.units=number("tracking","units_per_meter",1.f,.25f,4.f);s.pointerPixels=(int)number("cinema","pointer_pixels",9,3,32);
    s.nativeEyeTransfer=GetPrivateProfileIntA("performance","native_eye_transfer",1,path)!=0;
    s.singleHudPass=GetPrivateProfileIntA("performance","single_hud_pass",1,path)!=0;
    s.batchTransfer=GetPrivateProfileIntA("performance","batch_transfer",1,path)!=0;
    s.directEyeAtlas=GetPrivateProfileIntA("performance","direct_eye_atlas",1,path)!=0;
    s.umaDirectReadback=GetPrivateProfileIntA("performance","uma_direct_readback",1,path)!=0;
    s.dynamicUpload=GetPrivateProfileIntA("performance","dynamic_upload",1,path)!=0;
    s.fastBodyFilter=GetPrivateProfileIntA("performance","fast_body_filter",1,path)!=0;
    s.drawProfiling=GetPrivateProfileIntA("performance","draw_profiling",0,path)!=0;
    s.gpuTiming=GetPrivateProfileIntA("performance","gpu_timing",0,path)!=0;
    char timingOverride[8]{};if(GetEnvironmentVariableA("BF2VR_GPU_TIMING",timingOverride,sizeof(timingOverride))==1)
        s.gpuTiming=timingOverride[0]=='1';
    s.directMsaaResolve=GetPrivateProfileIntA("performance","direct_msaa_resolve",1,path)!=0;
    char resolveOverride[8]{};if(GetEnvironmentVariableA("BF2VR_DIRECT_MSAA",resolveOverride,sizeof(resolveOverride))==1)
        s.directMsaaResolve=resolveOverride[0]=='1';
    s.singlePassDesktop=GetPrivateProfileIntA("performance","single_pass_desktop",1,path)!=0;
    char desktopOverride[8]{};if(GetEnvironmentVariableA("BF2VR_DESKTOP_ONE_PASS",desktopOverride,sizeof(desktopOverride))==1)
        s.singlePassDesktop=desktopOverride[0]=='1';
    s.reuseTransferImages=GetPrivateProfileIntA("performance","reuse_transfer_images",1,path)!=0;
    char reuseOverride[8]{};if(GetEnvironmentVariableA("BF2VR_REUSE_IMAGES",reuseOverride,sizeof(reuseOverride))==1)
        s.reuseTransferImages=reuseOverride[0]=='1';
    s.sharedGpuTransfer=GetPrivateProfileIntA("performance","shared_gpu_transfer",1,path)!=0;
    char sharedOverride[8]{};if(GetEnvironmentVariableA("BF2VR_SHARED_TRANSFER",sharedOverride,sizeof(sharedOverride))==1)
        s.sharedGpuTransfer=sharedOverride[0]=='1';
    s.legacyScriptLoop=GetPrivateProfileIntA("performance","legacy_script_loop",s.enabled?0:1,path)!=0;
    s.menuPollMs=GetPrivateProfileIntA("performance","menu_poll_ms",s.enabled?100:0,path);
    if(s.menuPollMs>250)s.menuPollMs=s.enabled?100:0;
    s.turnDeadzone=number("input","turn_deadzone",.22f,.05f,.8f);
    s.moveDeadzone=number("input","move_deadzone",.25f,.05f,.8f);return s;
}
namespace { ULONGLONG tuningLast=0; }
void InvalidateTuning(){tuningLast=0;}
TuneSettings Tuning(){
    static TuneSettings s;auto& last=tuningLast;const auto now=GetTickCount64();
    if(last&&now-last<500)return s;
    const bool forced=last==0;last=now;
    char path[MAX_PATH];sprintf_s(path,"%svr_stereo.ini",GamePath());
    // Keep the existing live-edit polling interval, but parse the complete
    // catalog only after an edit. Menu Apply invalidates this cache explicitly.
    // On a metadata failure use the original reader, including its defaults.
    static WIN32_FILE_ATTRIBUTE_DATA previous{};static bool stampValid=false;
    WIN32_FILE_ATTRIBUTE_DATA stamp{};
    const bool haveStamp=GetFileAttributesExA(path,GetFileExInfoStandard,&stamp)!=FALSE;
    const bool unchanged=haveStamp&&stampValid&&
        CompareFileTime(&stamp.ftLastWriteTime,&previous.ftLastWriteTime)==0&&
        CompareFileTime(&stamp.ftCreationTime,&previous.ftCreationTime)==0&&
        stamp.nFileSizeHigh==previous.nFileSizeHigh&&stamp.nFileSizeLow==previous.nFileSizeLow;
    if(!forced&&unchanged)return s;
    // Snapshot before reading: an edit during the reads triggers another load
    // at the next poll instead of being mistaken for an already-loaded version.
    previous=stamp;stampValid=haveStamp;
    const auto number=[&](const char* section,const char* key,float def,float lo,float hi){
        char d[32],b[32];sprintf_s(d,"%.4f",def);GetPrivateProfileStringA(section,key,d,b,32,path);
        char* end=nullptr;const float f=strtof(b,&end);
        return end!=b&&!*end&&std::isfinite(f)&&f>=lo&&f<=hi?f:def;
    };
    const auto choice=[&](const char* key,float max){
        const float value=number("graphics",key,0.f,0.f,max);
        return value==std::floor(value)?value:0.f;
    };
    const auto& atmosphere=Atmosphere::Installed();
    const float shared=choice("time_of_day",3.f);
    const float selected=number("graphics",atmosphere.Key(),shared,0.f,(float)(Atmosphere::choiceCount-1));
    s.timeOfDay=selected==std::floor(selected)&&atmosphere.Available((int)selected)?selected:0.f;
    s.weatherVisibility=choice("weather_visibility",2.f);
    const float toyPreset=number("toy_soldiers",ToyOnFootKey(),4.f,0.f,4.f);
    s.toySoldierPreset=toyPreset==std::floor(toyPreset)?toyPreset:4.f;
    const char* vehicleKeys[]={"class_ground","class_boats","class_helicopters","class_jets"};
    for(int i=0;i<4;++i){
        int initial=(int)std::lround(100.f*ToyProfileScale(vehicleKeys[i]));
        const float v=number("toy_soldiers",vehicleKeys[i],(float)initial,5,100);
        s.toyVehiclePercent[i]=(v==5||v==10||v==25||v==100)?v:(float)initial;
    }
    const float other=number("toy_soldiers","class_soldiers",100,5,100);
    s.toyOtherPercent=(other==5||other==10||other==25)?other:100.f;
    s.toyLinkSizes=number("toy_soldiers","link_sizes",0,0,1)==1.f;
    const float toySpeed=number("toy_soldiers","on_foot_speed",0.f,0.f,2.f);
    s.toyFootSpeed=toySpeed==std::floor(toySpeed)?toySpeed:0.f;
    s.menuOpacity=number("menu","opacity_percent",50.f,0.f,100.f);
    s.gpuCompatibility=number("graphics","compatibility",0.f,0.f,2.f);
    s.adaptiveReadback=GetPrivateProfileIntA("graphics","adaptive_readback",1,path)!=0;
    s.resolutionMode=number("graphics","resolution_mode",0.f,0.f,2.f);
    s.eyeResolutionPercent=number("graphics","eye_resolution_percent",100.f,25.f,150.f);
    s.steamLaunch=GetPrivateProfileIntA("graphics","steam_launch",0,path)!=0;
    const bool viewEnabled=GetPrivateProfileIntA("graphics","enhanced_view_distance",0,path)!=0;
    const float viewScale=number("graphics","view_distance_scale",2.f,1.f,4.f);
    if(viewEnabled!=s.enhancedViewDistance||viewScale!=s.viewDistanceScale)
        Log("DISTANCE166 preference enabled=%d multiplier=%.2fx",viewEnabled?1:0,viewScale);
    s.enhancedViewDistance=viewEnabled;s.viewDistanceScale=viewScale;
    ModelDetail::ConfigureViewDistance(viewEnabled,viewScale);
    const bool detailEnabled=GetPrivateProfileIntA("graphics","enhanced_model_detail",0,path)!=0;
    const float detailDistance=number("graphics","model_detail_distance",2.f,1.f,4.f);
    if(detailEnabled!=s.enhancedModelDetail||detailDistance!=s.modelDetailDistance)
        Log("LOD155 preference enabled=%d distance=%.2fx; Off bypasses scene override",detailEnabled?1:0,detailDistance);
    s.enhancedModelDetail=detailEnabled;s.modelDetailDistance=detailDistance;
    ModelDetail::Configure(s.enhancedModelDetail,s.modelDetailDistance);
    const bool sceneryEnabled=GetPrivateProfileIntA("graphics","enhanced_scenery_detail",0,path)!=0;
    const float sceneryDistance=number("graphics","scenery_detail_distance",2.f,1.f,4.f);
    if(sceneryEnabled!=s.enhancedSceneryDetail||sceneryDistance!=s.sceneryDetailDistance)
        Log("LOD155 scenery preference enabled=%d distance=%.2fx",sceneryEnabled?1:0,sceneryDistance);
    s.enhancedSceneryDetail=sceneryEnabled;s.sceneryDetailDistance=sceneryDistance;
    ModelDetail::ConfigureScenery(sceneryEnabled,sceneryDistance);
    s.highestModelDetail=GetPrivateProfileIntA("graphics","highest_model_detail",0,path)!=0;
    s.highestSceneryDetail=GetPrivateProfileIntA("graphics","highest_scenery_detail",0,path)!=0;
    ModelDetail::ConfigureHighest(s.highestModelDetail,s.highestSceneryDetail);
    const bool snap=GetPrivateProfileIntA("input","snap_turn",0,path)!=0;
    const bool smooth=!snap&&GetPrivateProfileIntA("input","smooth_turn",1,path)!=0;
    const float turn=number("input","turn_speed",240.f,10.f,1500.f);
    static bool turnReported=false;
    if(!turnReported||smooth!=s.smoothTurn||turn!=s.turnSpeed){
        turnReported=true;Log("SETTINGS44 live turn smooth=%d speed=%.1f counts/s (%.2fx default)",smooth?1:0,turn,turn/240.f);
    }
    s.smoothTurn=smooth;s.turnSpeed=turn;
    s.virtualStock=GetPrivateProfileIntA("hands","virtual_stock",1,path)!=0;
    s.aimSmoothing=GetPrivateProfileIntA("hands","aim_smoothing",1,path)!=0;
    s.visualWeaponRecoil=GetPrivateProfileIntA("hands","visual_weapon_recoil",0,path)!=0;
    s.firingCameraShake=GetPrivateProfileIntA("camera","firing_shake",0,path)!=0;
    s.firingCameraShakeStrength=number("camera","firing_shake_strength",25.f,0.f,100.f);
    s.vehicleCameraShake=GetPrivateProfileIntA("camera","vehicle_firing_shake",0,path)!=0;
    s.vehicleCameraShakeStrength=number("camera","vehicle_shake_strength",25.f,0.f,100.f);
    s.sniperStabilization=GetPrivateProfileIntA("scopes","sniper_stabilization",0,path)!=0;
    s.sniperStability=number("scopes","sniper_stability",60.f,0.f,100.f);
    s.snapTurn=snap;
    s.snapAngle=number("input","snap_angle",45.f,15.f,90.f);
    s.hmdMovement=GetPrivateProfileIntA("input","hmd_movement",1,path)!=0;
    s.roomscale=GetPrivateProfileIntA("input","roomscale",1,path)!=0;
    s.wingsuit=GetPrivateProfileIntA("input","wingsuit",0,path)!=0;
    s.roomscaleRadius=number("input","roomscale_radius",.18f,.08f,.5f);
    s.helmetDeathView=GetPrivateProfileIntA("body","helmet_death_view",1,path)!=0;
    s.vehicleHelmetDeathView=GetPrivateProfileIntA("vehicle","helmet_death_view",1,path)!=0;
    s.bodySlots=GetPrivateProfileIntA("inventory","body_slots",1,path)!=0;
    s.grenadeCooking=GetPrivateProfileIntA("inventory","grenade_cooking",0,path)!=0;
    s.physicalRadio=GetPrivateProfileIntA("input","physical_radio",1,path)!=0;
    s.radioSensitivity=number("input","radio_sensitivity",3.f,1.f,5.f);
    s.gluedItems=GetPrivateProfileIntA("inventory","glued_items",0,path)!=0;
    s.manualReload=GetPrivateProfileIntA("reload","manual",1,path)!=0;
    s.magazineGuide=GetPrivateProfileIntA("reload","magazine_guide",1,path)!=0;
    s.holdGrip=GetPrivateProfileIntA("inventory","hold_grip",1,path)!=0;
    s.spawnEmptyHands=GetPrivateProfileIntA("inventory","spawn_empty_hands",1,path)!=0;
    s.physicalDefib=GetPrivateProfileIntA("inventory","physical_defib",1,path)!=0;
    s.assistedRevive=GetPrivateProfileIntA("inventory","assisted_revive",0,path)!=0;
    s.slotHeight=number("inventory","hip_below_head",.72f,.45f,1.1f);
    s.slotRadius=number("inventory","slot_radius",.15f,.08f,.23f);
    s.pistolChest=GetPrivateProfileIntA("inventory","pistol_chest",1,path)!=0;
    const float chestDefault[]={.03f,-.03f,-.20f};
    const char* rotationKeys[]={"pitch","yaw","roll"};
    for(int axis=0;axis<3;++axis){char key[48];sprintf_s(key,"secondary_chest_%c","xyz"[axis]);
        s.pistolChestOffset[axis]=number("inventory_slots",key,chestDefault[axis],-1.25f,1.25f);
        sprintf_s(key,"secondary_chest_%s",rotationKeys[axis]);
        s.pistolChestRotation[axis]=number("inventory_slots",key,0.f,-180.f,180.f);}

    const char* slots[]={"left_shoulder","right_shoulder","primary","secondary","grenade","knife","rear_head"};
    for(int i=0;i<7;++i)for(int axis=0;axis<3;++axis){
        char key[48];sprintf_s(key,"%s_%c",slots[i],"xyz"[axis]);
        s.slotOffsets[i][axis]=number("inventory_slots",key,0.f,-1.25f,1.25f);
        sprintf_s(key,"%s_%s",slots[i],rotationKeys[axis]);
        s.slotRotations[i][axis]=number("inventory_slots",key,0.f,-180.f,180.f);
    }
    s.bodyHeadFollow=GetPrivateProfileIntA("body","head_follow",1,path)!=0;
    s.hudScale=number("hud","scale",.85f,.35f,1.4f);
    s.hudDepth=number("hud","depth",12.f,2.f,30.f);
    s.hudFov=number("hud","vertical_fov",60.f,30.f,90.f);
    s.vehicleHudStrength=number("hud","vehicle_opacity",1.f,1.f,4.f);
    s.gunCrosshair=GetPrivateProfileIntA("hud","gun_crosshair",1,path)!=0;
    s.hideCrosshairAtSights=GetPrivateProfileIntA("hud","hide_crosshair_at_sights",1,path)!=0;
    s.crosshairHideSensitivity=number("hud","crosshair_hide_sensitivity",70.f,25.f,150.f);
    s.gunScopes=GetPrivateProfileIntA("scopes","enable",1,path)!=0;
    s.scopeMagnification=number("scopes","magnification",4.f,1.f,8.f);
    s.launcherMagnification=number("scopes","launcher_magnification",1.5f,1.f,4.f);
    s.gunCrosshairDistance=number("hud","gun_crosshair_distance",25.f,3.f,100.f);
    s.gunCrosshairDegrees=number("hud","gun_crosshair_degrees",.6f,.15f,2.f);
    s.headAim=GetPrivateProfileIntA("vehicle","head_aim",1,path)!=0;
    // Missing key retains the r168 choice. Retired r169 mode 2 migrates to
    // native controls/free look; never reactivate experimental combined input.
    s.turretControl=std::round(number("vehicle","turret_control",s.headAim?0.f:1.f,0.f,2.f));
    if(s.turretControl==2.f)s.turretControl=1.f;
    s.headAim=s.turretControl!=1.f;
    s.gunnerPositionLock=GetPrivateProfileIntA("vehicle","gunner_position_lock",1,path)!=0;
    s.tankShellCamera=GetPrivateProfileIntA("vehicle","tank_shell_camera",0,path)!=0;
    s.sniperBulletCamera=GetPrivateProfileIntA("scopes","sniper_bullet_camera",0,path)!=0;
    s.sniperCameraStyle=number("scopes","sniper_camera_style",0.f,0.f,1.f);
    s.sniperCameraStyle=s.sniperCameraStyle==1.f?1.f:0.f;
    s.sniperOneShot=GetPrivateProfileIntA("scopes","sniper_one_shot",0,path)!=0;
    s.sniperWindowPenetration=GetPrivateProfileIntA("scopes","sniper_window_penetration",0,path)!=0;
    // Retired sniper_camera_speed is deliberately ignored; camera speed is fixed.
    s.sniperReticleStyle=number("scopes","sniper_reticle_style",0.f,0.f,1.f);
    s.sniperReticleStyle=s.sniperReticleStyle==1.f?1.f:0.f;
    s.tankShellStyle=GetPrivateProfileIntA("vehicle","tank_shell_style",1,path)==0?0.f:1.f;
    s.firingHaptics=GetPrivateProfileIntA("haptics","firing",1,path)!=0;
    // Older saves used one firing switch for both weapon categories.
    s.vehicleFiringHaptics=GetPrivateProfileIntA("haptics","vehicle_firing",s.firingHaptics?1:0,path)!=0;
    s.vehicleDamageHaptics=GetPrivateProfileIntA("haptics","vehicle_damage",1,path)!=0;
    s.handheldHapticStrength=number("haptics","handheld_strength",100.f,0.f,250.f);
    s.vehicleHapticStrength=number("haptics","vehicle_strength",100.f,0.f,250.f);
    s.damageHapticStrength=number("haptics","damage_strength",100.f,0.f,250.f);
    s.immersiveDriving=GetPrivateProfileIntA("vehicle","immersive_driving",0,path)!=0;
    s.showVehicleBody=GetPrivateProfileIntA("vehicle","show_body",1,path)!=0;
    s.drivingThrottle=std::round(number("vehicle","driving_throttle",0.f,0.f,1.f));
    s.showNativeFullBody=GetPrivateProfileIntA("body","show_native_full_body",0,path)!=0;
    s.useNativeArms=GetPrivateProfileIntA("body","use_native_arms",1,path)!=0;
    s.bodyWeaponDepth=GetPrivateProfileIntA("body","weapon_depth",1,path)!=0;
    s.highDetailHands=GetPrivateProfileIntA("body","high_detail_hands",1,path)!=0;
    s.bodySetback=number("body","setback",.06f,0.f,.15f);
    s.aimStickSpeed=number("vehicle","aim_stick_speed",75.f,10.f,180.f);
    s.headGain=number("vehicle","head_gain",4000.f,100.f,10000.f);
    s.headMaxSpeed=number("vehicle","head_max_speed",900.f,50.f,2000.f);
    s.headPitchSign=GetPrivateProfileIntA("vehicle","invert_head_pitch",0,path)?1.f:-1.f;
    s.flightSpeed=number("vehicle","flight_speed",300.f,20.f,1500.f);
    s.flightPitchSign=GetPrivateProfileIntA("vehicle","invert_flight_pitch",0,path)?1.f:-1.f;
    return s;
}
void Log(const char* format,...){
    static SRWLOCK lock=SRWLOCK_INIT;AcquireSRWLockExclusive(&lock);
    char path[MAX_PATH];sprintf_s(path,"%sbf2_clean_vr.log",GamePath());FILE* f=nullptr;
    if(fopen_s(&f,path,"a")==0&&f){SYSTEMTIME t;GetLocalTime(&t);fprintf(f,"[%02u:%02u:%02u.%03u] ",t.wHour,t.wMinute,t.wSecond,t.wMilliseconds);va_list a;va_start(a,format);vfprintf(f,format,a);va_end(a);fputc('\n',f);fclose(f);}ReleaseSRWLockExclusive(&lock);
}
bool Foreground(HWND w){DWORD pid=0;GetWindowThreadProcessId(GetForegroundWindow(),&pid);return w&&pid==GetCurrentProcessId();}
}
