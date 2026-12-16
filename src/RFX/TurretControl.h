#pragma once
#include <cmath>
namespace CleanVR {
enum class TurretControl { Head=0, FreeLook=1 };
inline TurretControl TurretMode(float value){
    // Legacy r169 value 2 is retired; use the proven native/free-look mode.
    return !std::isfinite(value)||value<.5f?TurretControl::Head:TurretControl::FreeLook;
}
inline const char* TurretModeName(float value){
    switch(TurretMode(value)){
    case TurretControl::FreeLook:return "Mouse/joystick + free look";
    default:return "Head aiming";
    }
}
inline const char* TurretModeHelp(float value){
    switch(TurretMode(value)){
    case TurretControl::FreeLook:return "Mouse / HOTAS / stick aims the turret. Camera follows it; your head looks freely.";
    default:return "Your head aims the turret. The VR right stick turns the aiming center.";
    }
}
inline float NextTurretMode(float value,int /*direction*/){
    // With two choices, either arrow selects the other mode.
    return TurretMode(value)==TurretControl::Head?1.f:0.f;
}
}
