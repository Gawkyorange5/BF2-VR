// Native goggles input only: BF2 owns the toggle, charge, effect and sound.
// Either trigger can operate the helmet; neither grip button is repurposed.
struct NightVisionGesture {
    bool armed[2]{},down[2]{},consumed[2]{};
    std::uint64_t origin=0;
    ULONGLONG tick=0;
} nightVisionGesture;

void ResetNightVisionGesture(){nightVisionGesture={};}

bool AtNightVisionHelmet(const Runtime::Frame& f,int hand){
    if(!Rigid(f.head)||!Rigid(f.hands[hand].grip))return false;
    // Tracking metres, relative to the actual head (including pitch/roll):
    // +X right, +Y up, +Z forward. Keep ordinary sight/trigger positions
    // below the helmet zone. The volume follows recentering and player height.
    const Vec p=Point(Position(f.hands[hand].grip),Inverse(f.head));
    return std::abs(p.x)<=.24f && p.y>=.035f && p.y<=.34f && p.z>=-.16f && p.z<=.26f;
}

void UpdateNightVisionGesture(const Runtime::Frame& f,bool allowed){
    auto& s=nightVisionGesture;const auto now=GetTickCount64();
    const bool fresh=f.valid&&f.focused&&f.tick&&now>=f.tick&&now-f.tick<=150;
    if(!fresh){
        for(int h=0;h<2;++h)s.armed[h]=s.down[h]=false;
        return; // keep a consumed press blocked until a tracked release
    }
    if(!s.tick||s.origin!=f.origin||f.tick<s.tick||f.tick-s.tick>200){
        for(int h=0;h<2;++h)s.armed[h]=s.down[h]=false;
    }
    s.origin=f.origin;s.tick=f.tick;
    bool toggled=false;
    for(int h=0;h<2;++h){
        const auto& hand=f.hands[h];
        if(!hand.gripValid||!hand.aimValid||!std::isfinite(hand.trigger)){
            s.armed[h]=s.down[h]=false;continue;
        }
        const bool down=Hysteresis(s.down[h],hand.trigger);
        const bool pressed=down&&!s.down[h]&&s.armed[h];s.down[h]=down;
        if(hand.trigger<.40f){s.armed[h]=true;s.consumed[h]=false;}
        else if(down)s.armed[h]=false;
        if(!pressed||!allowed||!AtNightVisionHelmet(f,h)||!Engine::LocalAlive()||
           Engine::MenuActive()||Engine::GrenadePrimed()||!Engine::NightVisionAvailable())continue;
        s.consumed[h]=true;
        // Select7 is already the native keyboard-7 route. Reuse its one
        // key state instead of maintaining duplicate owners for the same key.
        // Two hands in one frame, or a second press during the 120ms pulse,
        // cannot send a double toggle. Require a fresh release before retrying.
        if(!toggled&&pulseUntil[Select7]<=f.tick&&!held[Select7]){
            Pulse(Select7,f.tick);toggled=true;
            Runtime::Haptic(h,.30f,40);
            Log("NV161 helmet trigger hand=%s: native night-vision key 7",h?"right":"left");
        }
    }
}
