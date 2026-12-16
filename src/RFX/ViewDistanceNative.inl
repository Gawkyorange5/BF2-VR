// BF2 1.5 PostProduction's +8 interface implements fogStartEndAndBase at
// RendDX9+4FF90. In the complete object the authored air-fog range is +34/+38;
// +3C/+40 are the base/alpha and remain untouched. Native +50590 regenerates
// shader fog for EACH rendered view at scene +3096F, before terrain/world.
// No console/game-logic setting, server visibility, FOV or simulation changes.
bool viewDistanceProfile=false;
struct ViewDistancePair {
    void* post=nullptr;void* shader=nullptr;
    float fog[2]{},shaderFog[4]{};
    float lastFactor=1;void* lastTerrain=nullptr;
    bool previousEnhanced=false;int lastWeather=0;
    void End(){
        if(post){Copy(static_cast<BYTE*>(post)+0x34,fog,sizeof(fog));
            Copy(static_cast<BYTE*>(shader)+0xA8,shaderFog,sizeof(shaderFog));}
        post=shader=nullptr;
    }
    void Begin(ViewSave& world,int weather){
        End();const auto& pref=ModelDetail::Requested();
        if(!pref.viewDistance&&!previousEnhanced&&!weather&&!lastWeather)return; // untouched Off path
        auto* terrain=Value<BYTE*>(render,0x24B930);
        float factor=1;
        if(viewDistanceProfile&&(pref.viewDistance||weather)){
            auto* candidate=Value<BYTE*>(render,0x23F7C0);
            auto* parameters=Value<BYTE*>(render,0x23DDBC);
            if(candidate&&parameters&&Value<void*>(candidate)==render+0x1E2E34&&
               Copy(fog,candidate+0x34,sizeof(fog))&&Copy(shaderFog,parameters+0xA8,sizeof(shaderFog))){
                const auto p=ViewDistance::MakePlan(pref.viewDistance,pref.viewDistanceScale,world.nearZ,world.farZ,fog[0],fog[1]);
                float extended[]={p.fogStart,p.fogEnd};
                const bool reduced=Atmosphere::WeatherRange(weather,fog[0],fog[1],extended[0],extended[1]);
                if((p.factor>1||reduced)&&Copy(candidate+0x34,extended,sizeof(extended))){
                    post=candidate;shader=parameters;world.farZ=p.farZ;factor=p.factor;
                }
            }
        }
        // The native fog setter marks terrain +41C dirty. Do so only when the
        // effective setting/map changes, not every eye/frame; native terrain
        // then refreshes its cached material constants and clears the flag.
        if(factor!=lastFactor||terrain!=lastTerrain||weather!=lastWeather){
            if(terrain){const BYTE dirty=1;Copy(terrain+0x41C,&dirty,1);}
            Log("DISTANCE166 scale=%.2fx worldFar=%.1f fog=%.1f..%.1f; near/FOV/LOD/underwater fog retained",factor,world.farZ,post?fog[0]*factor:0,post?fog[1]*factor:0);
            lastFactor=factor;lastTerrain=terrain;lastWeather=weather;
        }
        previousEnhanced=factor>1;
    }
} viewDistancePair;

bool InstallViewDistanceProfile(){
    const BYTE airSet[]={0xD9,0x59,0x30,0x89,0x41,0x2C,0xD9,0x59,0x34,0xD9,0x59,0x38};
    const BYTE fogSource[]={0xD9,0x46,0x38,0xD9,0x46,0x34,0x8D,0x55,0xD4};
    const BYTE fogBase[]={0xD9,0x45,8,0xD8,0x4E,0x3C};
    const BYTE shaderWrite[]={0xD9,0x99,0xAC,0,0,0,0x89,0x81,0xA8,0,0,0,0xD9,0x99,0xB0,0,0,0,0xD9,0x99,0xB4,0,0,0};
    const BYTE updateBeforeWorld[]={0xE8,0x1C,0xFC,1,0,0x80,0xBE,0x9D,6,0,0,0};
    const BYTE terrainDirty[]={0xC6,0x80,0x1C,4,0,0,1};
    viewDistanceProfile=Match(render+0x4FFA1,airSet,sizeof(airSet))&&
        Match(render+0x506F9,fogSource,sizeof(fogSource))&&Match(render+0x50710,fogBase,sizeof(fogBase))&&
        Match(render+0x38CC1,shaderWrite,sizeof(shaderWrite))&&Match(render+0x3096F,updateBeforeWorld,sizeof(updateBeforeWorld))&&
        Match(render+0x4FFB6,terrainDirty,sizeof(terrainDirty));
    Log("DISTANCE166 native visibility/fog profile=%d; default OFF, render-only 1-4x bounded at 8000 units",viewDistanceProfile?1:0);
    return viewDistanceProfile;
}
