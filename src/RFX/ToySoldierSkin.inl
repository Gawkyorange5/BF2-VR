// BF2 queues third-person skinned meshes independently of the vehicle mesh.
// Bind by the actual player, soldier, and mesh. A player on foot follows the
// infantry setting, and a seated player follows the occupied hull instead.
struct ToySkinPlayer {void* player=nullptr;void* soldier=nullptr;void* mesh=nullptr;};
ToySkinPlayer toySkinPlayers[64]{};
unsigned toySkinCount=0;
float toyOtherSize=1.f;

void RefreshToySkins(){
    const auto& settings=Tuning();
    toyOtherSize=settings.toyOtherPercent*.01f;
    bool needed=toyOtherSize!=1.f||*ToyModPath();
    for(float percent:settings.toyVehiclePercent)needed|=percent!=100.f;
    if(!needed){toySkinCount=0;return;}
    void* manager=Class("PlayerManager");
    void* local=Value<void*>(manager,0x60);
    const auto table=Value<void*>(manager);
    // The retail map lookup and local-player accessor from CPlayerManager.
    if(!local||Value<void*>(table,8*4)!=game+0xD8020||Value<void*>(table,12*4)!=game+0x24E850){
        toySkinCount=0;return;
    }
    static void* lastLocal=nullptr;static ULONGLONG nextRead=0;
    const auto now=GetTickCount64();
    if(toySkinCount&&local==lastLocal&&now<nextRead)return;
    nextRead=now+100;lastLocal=local;toySkinCount=0;
    using ByIndex=void*(__thiscall*)(void*,int);
    const auto lookup=reinterpret_cast<ByIndex>(game+0xD8020);
    for(int id=0;id<64;++id){
        void* player=lookup(manager,id);
        if(!player||player==local||Value<int>(player,0xB8)!=id)continue;
        void* soldier=Value<void*>(Value<void*>(player,0xCC),4);
        if(Value<void*>(soldier)!=game+0x4E80F8)continue;
        void* mesh=Value<void*>(soldier,0x38);
        if(Value<void*>(mesh)==render+0x221410)toySkinPlayers[toySkinCount++]={player,soldier,mesh};
    }
}

bool PrepareToySkin(void* mesh,unsigned a,unsigned b,unsigned c){
    if(!eyeActive||!toySkinCount)return false;
    for(unsigned i=0;i<toySkinCount;++i){
        const auto& actor=toySkinPlayers[i];
        if(mesh!=actor.mesh)continue;
        if(Value<void*>(Value<void*>(actor.player,0xCC),4)!=actor.soldier||Value<void*>(actor.soldier,0x38)!=mesh)return false;
        auto* source=Value<const Mat*>(mesh,0x5C);
        Mat pose{};float current=0;
        if(!Read(source,0,pose)||!ToySoldiers::UnitVehicleFrame(pose,current))return false;
        void* seat=Value<void*>(Value<void*>(actor.player,0x80),4);
        if(!seat)return false;
        float target=toyOtherSize;
        if(seat==actor.soldier){
            if(target==1.f)return false;
            Vec feet=Position(pose);feet.y-=1.f;
            pose=ToySoldiers::Frame{feet,target}.Camera(pose);
        }else{
            if(!VehicleObject(seat))return false;
            VehicleSample s{};s.root=seat;
            unsigned depth=0;
            while(void* parent=Value<void*>(s.root,0x28)){
                if(++depth>24||parent==s.root||!VehicleObject(parent))return false;
                s.root=parent;
            }
            char hull[80]{};
            if(!VehicleName(Value<void*>(s.root,0x14),hull)||!Read(s.root,0x88,s.world)||
               !ToySoldiers::UnitVehicleFrame(s.world,s.rootScale))return false;
            target=s.rootScale*ToyProfileScale(hull);
            if(std::abs(target-current)<.0001f)return false;
            Mat attached{};
            if(AttachedVehicleWorld(actor.soldier,s,attached))SetPosition(pose,Position(attached));
        }
        const Mat display=ToySoldiers::Frame{Position(pose),target}.Mesh(pose);
        // SkinPrepare consumes +5C synchronously into the instance's own
        // draw constants (+360). Restore the game's matrix for later passes.
        const DWORD stale=0xffffffff;
        const auto world=reinterpret_cast<MeshWorld>(render+0x1A6CB0);
        world(mesh,&display);
        Copy(static_cast<BYTE*>(mesh)+0x350,&stale,4);
        __try {originalSkinPrepare(mesh,a,b,c);}
        __finally {
            world(mesh,source);
            Copy(static_cast<BYTE*>(mesh)+0x350,&stale,4);
        }
        return true;
    }
    return false;
}
