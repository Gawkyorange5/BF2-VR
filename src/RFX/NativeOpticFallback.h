#pragma once
// Mapping, not texture availability, controls fallback. A known native sight
// keeps its artwork even while its texture is being loaded or retried.
inline bool UseNativeOpticFallback(unsigned optic,bool launcher,bool stinger,unsigned hud,bool connectionRing){
    return optic==0&&!launcher&&!stinger&&hud==0&&!connectionRing;
}
