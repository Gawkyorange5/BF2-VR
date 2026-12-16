#pragma once
#include <cstring>
namespace CleanVR {
inline int SniperMuzzleArtwork(const char* name,int mod){
    struct Entry{const char* name;int style;};
    static const Entry entries[]={
        {"e_muzz_sniper",1},{"e_muzz_sniper_1ponly",1},
        {"e_muzz_g36",2},{"e_muzz_kord",3},
        {"e_muzz_ak101",4},{"e_muzz_ak101_1ponly",4},
        {"e_muzz_pkm",5},{"e_muzz_handgunsilenced",6},{"e_muzz_av",7}};
    if(!name||mod<0||mod>2)return 0;
    for(const auto& e:entries)if(!strcmp(name,e.name))return e.style==7&&mod!=2?0:e.style+(mod==2?7:0);
    // The separate silenced 1P/3P effects contain only smoke, no flash.
    // Never add a bright generic flash to those or unknown custom effects.
    return 0;
}
}
