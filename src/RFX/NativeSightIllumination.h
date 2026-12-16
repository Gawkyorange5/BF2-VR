#pragma once
// Audited native illuminated centers. Full red sniper range ladders, black
// etchings and unsupported-optic fallback retain their existing presentation.
inline float NativeSightIllumination(unsigned artwork){
    switch(artwork){
    case 2:case 16:case 18:case 19:case 24:case 25:case 26:case 27:
    case 28:case 29:case 30:case 31:case 33:case 34:case 35:case 38:case 44:return 3.f;
    default:return 0.f;
    }
}
inline float LauncherSightIllumination(unsigned hud){
    switch(hud){case 1:case 2:case 3:case 4:case 6:case 9:case 10:case 11:case 12:return 3.f;default:return 0.f;}
}
