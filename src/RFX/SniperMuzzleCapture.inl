void CaptureCinematicMuzzle(void* weapon,CinematicRiflePose& shot){
    shot.muzzleArt=0;
    void* getter=Value<void*>(Value<void*>(weapon),0xEC);
    if(!Code(getter,(HMODULE)game))return;
    void* node=reinterpret_cast<void*(__thiscall*)(void*)>(getter)(weapon);
    for(unsigned i=0;node&&i<64;++i){
        char name[80]{};Mat local{};
        if(Value<void*>(node,0x28)==weapon&&ReloadName(node,name)){
            const int art=SniperMuzzleArtwork(name,NativeOpticMod());
            if(art&&Value<void*>(Value<void*>(node),0x80)==game+0x31DB50&&
               Read(Value<void*>(node,0xCC),0,local)&&Rigid(local)&&Length(Position(local))<2.5f){
                shot.muzzle=Mul(local,shot.world);shot.muzzleArt=art;
                // A separate 1P emitter belongs to the detailed rifle used
                // by the snapshot. 3P-only offsets never compete with it.
                if(strstr(name,"_1ponly"))return;
            }
        }
        void* next=Value<void*>(node,0x2C);if(next==node)break;node=next;
    }
}
