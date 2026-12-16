// BF2 checks the seat's cameras when deciding whether to stow the kit.
// Drivers retain their registered cameras throughout boarding. Passenger
// seats restore their authored cameras immediately after the native call.
struct RoadSeatProfile { const char* root; const char* seat; const char* wheel; };
const RoadSeatProfile roadProfiles[]={
#include "RoadSeatProfiles.inl"
};
std::atomic<unsigned> roadVisit{0};
using RoadEnterFn=bool(__thiscall*)(void*,void*,void*,bool);
using RoadExitFn=bool(__thiscall*)(void*,void*,bool,bool);
RoadEnterFn roadEnterNative=nullptr;
RoadExitFn roadExitNative=nullptr;
void* WreckRetain(void*);
void WreckRelease(void*&);
struct RoadCamera {void* iface;void* object;void* definition;void* weak;int id;};
struct RoadRide {
    void* seat=nullptr;
    void* definition=nullptr;
    void* sentinel=nullptr;
    void* weak=nullptr;
    RoadCamera cameras[16]{};
    unsigned removed=0;
    int viewId=0;
};

bool RoadComponent(void* object,void* parent){
    for(unsigned depth=0;object&&depth<32;++depth){
        if(object==parent)return true;
        if(Value<void*>(object)==game+0x4F2430)return false;
        object=Value<void*>(object,0x28);
    }
    return false;
}
bool RoadWheel(void* root,const char* expected){
    // Controlled rotational bundles include nested wheels. Seat ownership
    // prevents identifying a gunner's traverse control as a steering wheel.
    void* pending[256]={Value<void*>(root,0x30)};
    unsigned queued=1;
    for(unsigned count=0;queued&&count<512;++count){
        void* part=pending[--queued];
        if(!part)continue;
        char name[80]{};
        void* definition=Value<void*>(part,0x14);
        if(Value<void*>(part)==game+0x507848&&VehicleTemplateName(definition,name)&&!strcmp(name,expected)){
            for(unsigned axis=0;axis<3;++axis)if(Value<int>(definition,0x28C+axis*4)==0)return true;
        }
        if(queued>253)return false;
        pending[queued++]=Value<void*>(part,0x2C);
        if(Value<void*>(part)!=game+0x4F2430)pending[queued++]=Value<void*>(part,0x30);
    }
    return false;
}
void* RoadSeatCamera(void* seat){
    if(!seat||!Value<unsigned>(seat,0x180))return nullptr;
    auto get=reinterpret_cast<void*(__thiscall*)(void*)>(game+0x1F6540);
    void* camera=get(static_cast<BYTE*>(seat)+0x154);
    using Query=void*(__thiscall*)(void*,unsigned);
    auto query=Value<Query>(Value<void*>(camera),0x0C);
    if(!Code(reinterpret_cast<void*>(query),reinterpret_cast<HMODULE>(game)))return nullptr;
    void* object=query(camera,Value<unsigned>(game,0x51C16C));
    return RoadComponent(object,seat)?object:nullptr;
}
bool RoadProfile(void* seat){
    if(Value<void*>(seat)!=game+0x4F2430||!VehicleObject(seat))return false;
    void* root=seat;
    for(unsigned depth=0;Value<void*>(root,0x28);++depth){
        if(depth==24)return false;
        root=Value<void*>(root,0x28);
    }
    char hull[80]{},place[80]{};
    if(!VehicleName(Value<void*>(root,0x14),hull)||!VehicleName(Value<void*>(seat,0x14),place))return false;
    // The native seat must attach its soldier directly to this PCO.
    void* mount=Value<void*>(seat,0x250);
    if(mount&&mount!=seat)return false;
    const auto begin=Value<std::uintptr_t>(seat,0x1C0),end=Value<std::uintptr_t>(seat,0x1C4);
    if(end<begin||end-begin>128||(end-begin)%4)return false;
    for(auto address=begin;address<end;address+=4){
        void* weapon=Value<void*>(reinterpret_cast<void*>(address));
        char name[80]{};
        if(!VehicleTemplateName(Value<void*>(weapon,0x14),name)||!strstr(name,"horn"))return false;
    }
    for(const auto& entry:roadProfiles)
        if(!strcmp(hull,entry.root)&&!strcmp(place,entry.seat)&&RoadWheel(root,entry.wheel))return true;
    return false;
}
using RoadCameraRegistration=void(__thiscall*)(void*,void*);
void RestoreRoadRide(RoadRide& ride){
    const bool alive=ride.seat&&Value<void*>(ride.weak,4)==ride.seat&&Value<void*>(ride.seat)==game+0x4F2430&&
        Value<void*>(ride.seat,0x14)==ride.definition&&Value<void*>(ride.seat,0x17C)==ride.sentinel;
    auto add=reinterpret_cast<RoadCameraRegistration>(game+0x1F9530);
    bool restoredView=false;
    for(unsigned i=0;i<ride.removed;++i){
        const auto& c=ride.cameras[i];
        if(alive&&Value<void*>(c.weak,4)==c.object&&Value<void*>(c.object,0x14)==c.definition&&RoadComponent(c.object,ride.seat)){
            add(static_cast<BYTE*>(ride.seat)+0x154,c.iface);
            restoredView|=c.id==ride.viewId;
        }
    }
    if(restoredView){
        auto select=reinterpret_cast<void(__thiscall*)(void*,int)>(game+0x1F7C80);
        select(static_cast<BYTE*>(ride.seat)+0x154,ride.viewId);
    }
    for(auto& camera:ride.cameras)WreckRelease(camera.weak);
    WreckRelease(ride.weak);ride={};
}
bool PrepareRoadRide(void* seat,RoadRide& ride){
    if(!RoadProfile(seat)||Value<void*>(seat,0x154)!=game+0x4F22B8)return false;
    ride.seat=seat;ride.definition=Value<void*>(seat,0x14);ride.sentinel=Value<void*>(seat,0x17C);
    const unsigned count=Value<unsigned>(seat,0x180);
    if(count>16||!ride.sentinel)return false;
    // Validate the whole registry before touching it. A camera owned by
    // another PCO, or an unexpected tree, retains native vehicle behavior.
    void* pending[16]{};unsigned size=0,n=0;
    void* top=Value<void*>(ride.sentinel,4);
    if(top!=ride.sentinel)pending[size++]=top;
    while(size){
        void* node=pending[--size];
        if(!node||n>=count)return false;
        void* camera=Value<void*>(node,16);
        auto table=Value<BYTE*>(camera);
        using Query=void*(__thiscall*)(void*,unsigned);
        auto query=Value<Query>(table,0x0C);
        if(!Code(reinterpret_cast<void*>(query),reinterpret_cast<HMODULE>(game)))return false;
        void* object=query(camera,Value<unsigned>(game,0x51C16C));
        if(!object||!VehicleObject(object)||!RoadComponent(object,seat))return false;
        const int id=Value<int>(node,12);
        ride.cameras[n++]={camera,object,Value<void*>(object,0x14),nullptr,id};
        for(int link=0;link<=8;link+=8){
            void* child=Value<void*>(node,link);
            if(child==ride.sentinel)continue;
            if(size==16||!child||Value<void*>(child,4)!=node)return false;
            pending[size++]=child;
        }
    }
    if(n!=count)return false;
    if(n){
        auto getCamera=reinterpret_cast<void*(__thiscall*)(void*)>(game+0x1F6540);
        void* current=getCamera(static_cast<BYTE*>(seat)+0x154);
        ride.viewId=ride.cameras[0].id;
        for(unsigned i=0;i<n;++i){
            if(ride.cameras[i].iface==current){ride.viewId=ride.cameras[i].id;break;}
            if(ride.cameras[i].id==0)ride.viewId=0;
        }
    }
    ride.weak=WreckRetain(seat);
    if(!ride.weak)return false;
    for(unsigned i=0;i<n;++i){
        ride.cameras[i].weak=WreckRetain(ride.cameras[i].object);
        if(!ride.cameras[i].weak){RestoreRoadRide(ride);return false;}
    }
    auto remove=reinterpret_cast<RoadCameraRegistration>(game+0x1F7D80);
    for(unsigned i=0;i<n;++i){
        remove(static_cast<BYTE*>(seat)+0x154,ride.cameras[i].iface);
        ++ride.removed;
        if(Value<unsigned>(seat,0x180)!=n-i-1){RestoreRoadRide(ride);ride={};return false;}
    }
    return true;
}
void* RoadControlled(void* player){return Value<void*>(Value<void*>(player,0x80),4);}
struct RoadPlayerInput {float axis[64];unsigned mask[6];};
static_assert(sizeof(RoadPlayerInput)==0x118,"BF2 player input");
using RoadSampleFn=void(__thiscall*)(void*,RoadPlayerInput*,bool);
RoadSampleFn roadSampleNative=nullptr;
void SampleDriverAxes(void* seat,RoadPlayerInput& input);
#ifdef BF2VR_ROAD_SEAT_QA
int roadQaSelect=0;
int roadQaSeatKey=0;
int roadQaCameraKey=0;
float cameraQaLean=0;
bool cameraQaDriveTank=false;
Runtime::HandSample roadQaHands[2]{};
bool roadQaExit=false;
std::atomic<bool> roadQaSimulatingGrip{false};
#endif
void __fastcall SampleRoadInput(void* player,void*,RoadPlayerInput* input,bool remote){
    if(!remote&&input&&player==Player())SampleDriverAxes(RoadControlled(player),*input);
#ifdef BF2VR_ROAD_SEAT_QA
    if(!remote&&input&&cameraQaDriveTank&&player==Player()){
        input->axis[3]=1;input->axis[0]=.16f;input->mask[0]|=9;
    }
    if(roadQaExit&&!remote&&input&&player==Player()){input->axis[10]=1.f;input->mask[0]|=1u<<10;roadQaExit=false;}
    if(!remote&&input&&roadQaSeatKey&&player==Player()){
        const unsigned action=22+roadQaSeatKey;  // PIPositionSelect1..8
        input->axis[action]=1.f;input->mask[0]|=1u<<action;roadQaSeatKey=0;
    }
    if(!remote&&input&&roadQaCameraKey&&player==Player()){
        const unsigned action=38+roadQaCameraKey; // PICameraMode1..4 (F9..F12)
        input->axis[action]=1.f;input->mask[action/32]|=1u<<(action%32);roadQaCameraKey=0;
    }
#endif
    if(!remote&&input&&(roadActiveOwner.load()||roadInputOwner.load())&&player==Player()){
        void* seat=RoadControlled(player);void* owner=Soldier();
        if(seat&&owner&&seat!=owner&&(roadActiveSeat.load()==seat||(roadInputSeat.load()==seat&&roadInputOwner.load()==owner))){
            const bool firing=roadFiringSeat.load()==seat&&GetTickCount64()-roadInputTick.load()<150;
            // Both the integrated server and network client sample here,
            // before BF2 builds an action and derives fire press/release events.
            input->axis[roadPrimaryFire]=firing?1.f:0.f;
            input->mask[0]|=1u<<roadPrimaryFire;
#ifdef BF2VR_ROAD_SEAT_QA
            if(roadQaExit){
                input->axis[10]=1.f;input->mask[0]|=1u<<10;roadQaExit=false;
            }
            if(roadQaSelect){
                // Equivalent to the game's land control map number-key pulse.
                const unsigned action=13+roadQaSelect;
                input->axis[action]=1.f;input->mask[0]|=1u<<action;roadQaSelect=0;
            }
            static bool previous=false;
            if(previous!=firing){previous=firing;Log("ROADQA input native fire=%d seat=%p",firing,seat);}
#endif
        }
    }
    roadSampleNative(player,input,remote);
}
void PublishRoadSeat(void* seat){
    roadFiringSeat.store(nullptr);
    roadInputSeat.store(nullptr);
    roadInputOwner.store(nullptr);
    roadActiveSeat.store(seat);
    roadActiveOwner.store(seat?Soldier():nullptr);
}
using RoadChildActiveFn=bool(__thiscall*)(void*);
RoadChildActiveFn roadChildNative=nullptr;
thread_local void* roadBoarding=nullptr;
using RoadCameraMapFn=const void*(__thiscall*)(void*);
RoadCameraMapFn roadCameraMapNative=nullptr;
const void* __fastcall RoadCameraMap(void* pco,void*){
    // Soldier::enterVehicle reads only the camera count at this call site to
    // decide whether to stow its kit. Let it keep the kit while the driver's
    // own camera, controller, engine and wheel stay registered throughout.
    if(roadBoarding&&pco==static_cast<BYTE*>(roadBoarding)+0x154&&_ReturnAddress()==game+0x1ACB63){
        static const unsigned empty[3]={};
        return empty;
    }
    return roadCameraMapNative(pco);
}
bool __fastcall RoadChildActive(void* pco,void*){
    void* seat=roadActiveSeat.load();
    if(seat&&static_cast<BYTE*>(seat)+0x154==pco){
        void* owner=roadActiveOwner.load();void* player=Player();
        if(owner&&player&&Value<void*>(Value<void*>(seat,0x170),4)==player&&
           Value<void*>(Value<void*>(seat,0x174),4)==owner&&Value<void*>(owner,0x28)==seat){
#ifdef BF2VR_ROAD_SEAT_QA
            static std::vector<void*> sites;void* from=_ReturnAddress();
            if(sites.size()<40&&std::find(sites.begin(),sites.end(),from)==sites.end()){
                sites.push_back(from);Log("ROADQA personal kit query caller=%x",unsigned((BYTE*)from-game));
            }
#endif
            return true;
        }
    }
    return roadChildNative(pco);
}
bool __fastcall EnterRoadSeat(void* server,void*,void* player,void* target,bool asDefault){
#ifdef BF2VR_ROAD_SEAT_QA
    static const bool stock=GetEnvironmentVariableW(L"BF2VR_ROAD_QA_TRANSFERS_STOCK",nullptr,0)>0;
    if(stock)return roadEnterNative(server,player,target,asDefault);
    static unsigned events=0;
    if(++events<=3||player==Player())Log("ROADQA native enter player=%p local=%p target=%p targetVT=%p server=%p def=%d",player,Player(),target,Value<void*>(target),server,asDefault);
#endif
    if(player!=Player()||!player||!SniperOffline())return roadEnterNative(server,player,target,asDefault);
    void* old=roadActiveSeat.load();
    if(old==target&&RoadControlled(player)==target)return roadEnterNative(server,player,target,asDefault);
    RoadRide entry{};
    // The native driver transaction initializes the engine and selects the
    // land input map. Removing its camera here leaves a stationary vehicle
    // even when the engine receives full throttle on every simulation tick.
    const bool driver=target&&!Value<void*>(target,0x28)&&RoadProfile(target);
    const bool personal=driver||PrepareRoadRide(target,entry);
    const unsigned cameras=driver?Value<unsigned>(target,0x180):entry.removed;
    void* previous=roadBoarding;
    roadBoarding=driver?target:nullptr;
    const bool ok=roadEnterNative(server,player,target,asDefault);
    roadBoarding=previous;
    if(entry.weak)RestoreRoadRide(entry);
    void* actual=RoadControlled(player);
    if(personal&&actual==target){PublishRoadSeat(target);++roadVisit;}
    else if(old&&actual!=old){PublishRoadSeat(nullptr);++roadVisit;}
    if(personal)Log("Road seats: enter actual=%p requested=%p cameras=%u success=%d",actual,target,cameras,ok);
    return ok;
}
bool __fastcall ExitRoadSeat(void* server,void*,void* player,bool replicate,bool script){
    void* old=roadActiveSeat.load();
    if(!player||player!=Player()||!old)return roadExitNative(server,player,replicate,script);
    // BF2 restores the soldier's own kit and AI membership during leave.
    // Match the native passenger entry for that transaction as well.
    RoadRide leaving{};
    const bool personal=RoadControlled(player)==old&&Value<void*>(old,0x28)&&PrepareRoadRide(old,leaving);
    const bool ok=roadExitNative(server,player,replicate,script);
    if(personal)RestoreRoadRide(leaving);
    if(RoadControlled(player)!=old){PublishRoadSeat(nullptr);++roadVisit;}
    return ok;
}
void UpdateRoadLifetime(){
    void* old=roadActiveSeat.load();
    if(old&&(RoadControlled(Player())!=old||Soldier()!=roadActiveOwner.load())){
        PublishRoadSeat(nullptr);++roadVisit;
    }
}
bool InstallRoadSeats(){
    const BYTE enter[]={0x55,0x8B,0xEC,0x83,0xEC,0x4C},leave[]={0x55,0x8B,0xEC,0x83,0xEC,0x08};
    const BYTE sample[]={0x55,0x8B,0xEC,0x83,0xEC,0x08};
    if(!vehicleProfile||!Config().hands||Value<void*>(game,0x4A9E38+0xA0)!=game+0xC7920||
       Value<void*>(game,0x4A9E38+0xA4)!=game+0xC6D40||Value<void*>(game,0x4F22B8+0x54)!=game+0x1F9530||
       Value<void*>(game,0x4F22B8+0x58)!=game+0x1F7D80||!Match(game+0xC7920,enter,sizeof(enter)))return false;
    if(Value<void*>(game,0x4F22B8+0x44)!=game+0x1F6540||
       Value<void*>(game,0x4F22B8+0x48)!=game+0x1F7C80||
       Value<void*>(game,0x4F22B8+0x140)!=game+0x1F6860||
       Value<void*>(game,0x4AC530+0x40)!=game+0xFE020)return false;
    const auto init=MH_Initialize();
    if(init!=MH_OK&&init!=MH_ERROR_ALREADY_INITIALIZED)return false;
    const BYTE kitCameraCount[]={0xFF,0x50,0x38,0x83,0x78,0x08,0x00};
    if(Value<void*>(game,0x4F22B8+0x38)!=game+0x1F6510||
       !Match(game+0x1ACB60,kitCameraCount,sizeof(kitCameraCount))||
       MH_CreateHook(game+0x1F6510,&RoadCameraMap,reinterpret_cast<void**>(&roadCameraMapNative))!=MH_OK||
       MH_EnableHook(game+0x1F6510)!=MH_OK)return false;
    if(MH_CreateHook(game+0x1F6860,&RoadChildActive,reinterpret_cast<void**>(&roadChildNative))!=MH_OK||
       MH_EnableHook(game+0x1F6860)!=MH_OK)return false;
    return
           Jump(game+0xFE020,sample,sizeof(sample),reinterpret_cast<void*>(&SampleRoadInput),reinterpret_cast<void**>(&roadSampleNative))&&
           Jump(game+0xC6D40,leave,sizeof(leave),reinterpret_cast<void*>(&ExitRoadSeat),reinterpret_cast<void**>(&roadExitNative))&&
           Jump(game+0xC7920,enter,sizeof(enter),reinterpret_cast<void*>(&EnterRoadSeat),reinterpret_cast<void**>(&roadEnterNative));
}
#ifdef BF2VR_ROAD_SEAT_QA
void RoadSeatTestTick();
#endif
