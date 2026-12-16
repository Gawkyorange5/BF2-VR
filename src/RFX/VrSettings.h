#pragma once
#include <Windows.h>
namespace CleanVR {
struct Settings {
    bool enabled=true,srgb=true,hands=true,reloadSounds=true;
    float reloadSoundVolume=1.f;
    int chargingHandle=1; // 0 legacy disabled, 1/2 required after every manual magazine reload
    float scale=.62f,distance=2.15f,pointerLift=.12f,units=1.f;
    int pointerPixels=9;
    float turnDeadzone=.22f,moveDeadzone=.25f;
    bool nativeEyeTransfer=true,singleHudPass=true,batchTransfer=true;
    bool dynamicUpload=true,fastBodyFilter=true;
    bool directEyeAtlas=true;
    bool umaDirectReadback=true;
    bool drawProfiling=false,gpuTiming=false;
    bool sharedGpuTransfer=true; // r135 private startup backend; restart required
    bool singlePassDesktop=true; // combine mirror world and HUD without changing headset images
    bool reuseTransferImages=true; // share existing HUD and sample existing desktop eye texture
    bool directMsaaResolve=true; // same-size X8 -> A8 resolve, with legacy fallback
    bool legacyScriptLoop=false;
    unsigned menuPollMs=100;
};
const Settings& Config();
// Called on the serialized game/render path, never on the loading keeper.
struct TuneSettings {
    float toySoldierPreset=4, toyFootSpeed=0;
    float toyOtherPercent=100;
    float toyVehiclePercent[4]={100,100,100,100};
    bool toyLinkSizes=false;
    float menuOpacity=50.f; // 0 = r156 transparency, 100 = fully opaque; header control
    float gpuCompatibility=0.f; // 0 automatic, 1 conservative, 2 original fast path
    bool adaptiveReadback=true; // bounded dGPU transfer choice; UMA retains its established path
    float resolutionMode=0.f; // 0 automatic OpenXR size, 1 custom %, 2 game setting
    float eyeResolutionPercent=100.f; // custom linear percentage, startup only
    bool steamLaunch=false;
    float timeOfDay=0.f, weatherVisibility=0.f;
    bool enhancedViewDistance=false;float viewDistanceScale=2.f;
    bool enhancedModelDetail=false;
    float modelDetailDistance=2.f; // native soldier/vehicle LOD distance multiplier; only when enabled
    bool enhancedSceneryDetail=false;
    bool highestModelDetail=false,highestSceneryDetail=false;
    float sceneryDetailDistance=2.f; // static meshes and terrain, independent of model detail
    bool smoothTurn=true;
    bool virtualStock=true;
    bool aimSmoothing=true;
    bool visualWeaponRecoil=false;
    bool firingCameraShake=false;
    float firingCameraShakeStrength=25.f;
    bool vehicleCameraShake=false;
    float vehicleCameraShakeStrength=25.f;
    bool sniperStabilization=false;
    float sniperStability=60.f;
    bool snapTurn=false,hmdMovement=true,roomscale=true;
    bool wingsuit=false;
    float snapAngle=45.f,roomscaleRadius=.18f;
    bool bodyHeadFollow=true;
    bool helmetDeathView=true,vehicleHelmetDeathView=true,bodySlots=true,physicalDefib=true;
    bool assistedRevive=false;
    bool holdGrip=true,spawnEmptyHands=true,gluedItems=false,manualReload=true,grenadeCooking=false;
    bool magazineGuide=true;
    bool physicalRadio=true;
    float radioSensitivity=3.f; // gain over the original shoulder selection travel
    float slotHeight=.72f,slotRadius=.15f;
    bool pistolChest=true;
    float pistolChestOffset[3]{.03f,-.03f,-.20f}; // independent from the retained secondary hip offsets
    float slotRotations[7][3]{}; // local X/Y/Z degrees; separate from live weapon grips
    float pistolChestRotation[3]{};
    float slotOffsets[7][3]{}; // metres in torso axes: right, up, forward
    float turnSpeed=240.f; // relative mouse counts/second; not degrees/second
    float hudScale=.85f,hudDepth=12.f,hudFov=60.f;
    float vehicleHudStrength=1.f;
    bool gunCrosshair=true,hideCrosshairAtSights=true;
    float crosshairHideSensitivity=70.f; // 100 = original r84 sight-hide volume
    bool gunScopes=true;
    float scopeMagnification=4.f;
    float launcherMagnification=1.5f;
    float gunCrosshairDistance=25.f,gunCrosshairDegrees=.6f;
    bool headAim=true; // derived compatibility flag; turretControl is the menu choice
    float turretControl=0.f; // 0 head aiming, 1 native controls/free look
    bool gunnerPositionLock=true;
    bool tankShellCamera=false;
    bool sniperBulletCamera=false;
    float sniperCameraStyle=0; // 0 existing bullet follow, 1 cinematic launch intro
    bool sniperOneShot=false;
    bool sniperWindowPenetration=false;
    float sniperReticleStyle=0.f; // 0 current yellow cross, 1 black duplex
    float tankShellStyle=1;
    bool firingHaptics=true,vehicleFiringHaptics=true,vehicleDamageHaptics=true;
    float handheldHapticStrength=100,vehicleHapticStrength=100,damageHapticStrength=100;
    bool immersiveDriving=false;
    bool showVehicleBody=true;
    float drivingThrottle=0; // 0 triggers, 1 left stick
    bool showNativeFullBody=false;
    bool useNativeArms=true;
    bool bodyWeaponDepth=true;
    bool highDetailHands=true;
    float bodySetback=.06f;
    float aimStickSpeed=75.f;
    float headGain=4000.f,headMaxSpeed=900.f,headPitchSign=-1.f;
    float flightSpeed=300.f,flightPitchSign=-1.f;
};
TuneSettings Tuning();
const char* GamePath();
const wchar_t* ToyModPath();
float ToyProfileScale(const char* name);
const char* ToyOnFootKey();
void Log(const char* format,...);
bool Foreground(HWND window);
}
