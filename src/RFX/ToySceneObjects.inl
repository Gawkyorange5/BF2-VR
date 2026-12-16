// Resolve game-owned meshes from the same live object collection used by
// Object.listObjectsOfTemplate. Rigid-body matrices remain owned by BF2.
struct ToyMeshOwner {
    void* object;
    void* root;
    void* definition;
    int group; // -1 for on-foot infantry
    float baked;
};
std::unordered_map<void*,ToyMeshOwner> toyOwners;
std::unordered_map<void*,void*> toySeats;
float toyRequested[4]={1,1,1,1};
float toyInfantry=1;
void* toyLocal=nullptr;
unsigned ToyModMask(){
    static const unsigned mask=[](){
        const auto mod=Atmosphere::ActiveMod();
        return mod=="bf2"?1u:mod=="xpack"?2u:mod=="dzb2"?4u:0u;
    }();
    return mask;
}
int ToyGroup(const char* name){
    const auto* first=std::begin(ToySoldiers::vehicleRoots);
    const auto* end=std::end(ToySoldiers::vehicleRoots);
    auto found=std::lower_bound(first,end,name,[](const auto& entry,const char* key){return strcmp(entry.name,key)<0;});
    for(;found!=end&&!strcmp(found->name,name);++found)if(found->mods&ToyModMask())return found->group;
    return -1;
}

bool TerrainHeight(const Vec&,float&);
bool WorldSegmentObject(const Vec&,const Vec&,void*,Vec&,void*&);
struct ToyContact {
    void* definition=nullptr;
    unsigned objectId=0;
    float authored=0,rest=0,clearance=0;
    Vec last{};
    bool measured=false;
    bool settled=false;
};
std::unordered_map<void*,ToyContact> toyContacts;
SRWLOCK toyContactLock=SRWLOCK_INIT;

float ToyHullDepth(void* definition){
    char name[80]{};
    if(!VehicleName(definition,name))return 0;
    struct Depth {const char* name;float depth;unsigned mods;};
    static constexpr Depth depths[]={
#include "ToyVehicleContact.inl"
    };
    auto it=std::lower_bound(std::begin(depths),std::end(depths),name,
        [](const Depth& d,const char* k){return strcmp(d.name,k)<0;});
    for(;it!=std::end(depths)&&!strcmp(it->name,name);++it)if(it->mods&ToyModMask())return it->depth;
    return 0;
}
bool ToySupport(const Vec& center,void* root,float reach,float& gap){
    Vec end=center;end.y-=reach;
    Vec point{};void* object=nullptr;
    if(WorldSegmentObject(center,end,root,point,object)){
        void* parent=object;
        for(unsigned i=0;parent&&parent!=root&&i<32;++i)parent=Value<void*>(parent,0x28);
        if(parent!=root&&point.y<=center.y&&point.y>=end.y){gap=center.y-point.y;return true;}
    }
    float h=0;
    if(!TerrainHeight(center,h)||h>center.y||h<end.y)return false;
    gap=center.y-h;return true;
}
ToyContact SampleToySupport(void* root,void* definition,unsigned id,const Mat& pose,float baked){
    const Vec origin=Position(pose);
    // Only the pre-simulation update writes this table, after sampling is complete.
    const auto found=toyContacts.find(root);
    ToyContact contact=found!=toyContacts.end()?found->second:ToyContact{};
    if(contact.definition!=definition||contact.objectId!=id){
        contact={};contact.definition=definition;contact.objectId=id;
        contact.authored=ToyHullDepth(definition)*baked;contact.rest=contact.authored;
    }
    const float range=std::max(contact.authored+1.f*baked,2.f*baked);
    float gap=0;const bool supported=ToySupport(origin,root,range,gap);
    const bool resting=contact.measured&&Length(Sub(origin,contact.last))<.012f*baked;
    // Wheels and deployable gear extend below the rigid chassis. Learn the
    // settled suspension height on its actual pad. Carry it into flight.
    const bool nearGear=contact.authored<=0||gap<=contact.authored+.35f*baked;
    if(supported&&resting&&nearGear&&!contact.settled){
        contact.rest=gap;contact.settled=true;
    }
    contact.clearance=supported?std::min(gap,contact.rest):contact.rest;
    contact.last=origin;contact.measured=true;
    return contact;
}
ToySoldiers::Frame ToyHullFrame(void* root,const Mat& pose,int group,float baked,float ratio){
    Vec pivot=Position(pose);
    if(ratio!=1.f&&group>=0&&group!=1){
        void* definition=Value<void*>(root,0x14);
        AcquireSRWLockShared(&toyContactLock);
        const auto found=toyContacts.find(root);
        const bool known=found!=toyContacts.end()&&found->second.definition==definition;
        const float cached=known?found->second.clearance:0.f;
        ReleaseSRWLockShared(&toyContactLock);
        // Spawned since the last sample. Use the authored hull depth until the
        // next tick measures the pad. Collision callbacks must never cast a ray.
        pivot.y-=known?cached:ToyHullDepth(definition)*baked;
    }
    return {pivot,ratio};
}

void IndexToyFamily(void* obj,const ToyMeshOwner& family,int depth,unsigned& budget){
    if(!obj||!budget||depth>32||(Value<unsigned>(obj,4)&1)||obj==toyLocal)return;
    --budget;
    void* mesh=Value<void*>(obj,0x38);
    auto* kind=Value<void*>(mesh);
    if(kind==render+0x221410||kind==render+0x21B350){
        auto entry=family;entry.object=obj;
        toyOwners[mesh]=entry;
    }
    for(void* child=Value<void*>(obj,0x30);child&&budget;){
        if(Value<void*>(child,0x28)!=obj||child==obj)break;
        void* next=Value<void*>(child,0x2C);
        IndexToyFamily(child,family,depth+1,budget);
        if(next==child||depth>=32||!budget)break;
        --budget;
        child=next;
    }
}

void IndexToyObject(void* obj){
    if(!obj||obj==toyLocal||(Value<unsigned>(obj,4)&1))return;
    const auto kind=Value<void*>(obj);
    const bool soldier=kind==game+0x4E80F8;
    if(!soldier&&kind!=game+0x4F2430)return;
    void* definition=Value<void*>(obj,0x14);
    void* root=obj;
    int group=-1;float baked=1.f;
    if(soldier){
        // An occupied soldier and its kit belong to the vehicle's frame.
        const auto mounted=toySeats.find(obj);
        if(mounted!=toySeats.end())root=mounted->second;
        for(unsigned n=0;n<24;++n){
            void* parent=Value<void*>(root,0x28);
            if(!parent)break;
            if(parent==root)return;
            root=parent;
        }
    }
    if(!soldier||root!=obj){
        definition=Value<void*>(root,0x14);
        char name[80]{};
        if(!VehicleName(definition,name)||(group=ToyGroup(name))<0)return;
        baked=ToyProfileScale(name);
    }
    unsigned budget=1024;
    IndexToyFamily(obj,{obj,root,definition,group,baked},0,budget);
}
void* ToyRegistryCall(void* manager,void* fn){
    using GetMap=void*(__thiscall*)(void*);
    __try{return reinterpret_cast<GetMap>(fn)(manager);}__except(EXCEPTION_EXECUTE_HANDLER){return nullptr;}
}
void* ToyRegistry(){
    // Retail Object.listObjectsOfTemplate calls the global ObjectManager's
    // slot 13, then iterates its ordered object-ID map. Validate the call
    // site before accessing this build-specific layout.
    static const bool profile=[](){
        const BYTE getter[]={0x8B,0x01,0xFF,0x50,0x34,0x8B,0xD8,0x8B,0x43,0x04,0x8B,0x30};
        return Value<void*>(game,0x3333F6)==game+0x608F58&&Match(game+0x3333FA,getter,sizeof(getter));
    }();
    if(!profile)return nullptr;
    void* manager=Value<void*>(game,0x608F58);
    auto fn=Value<void*>(Value<void*>(manager),0x34);
    if(!Code(fn,(HMODULE)game))return nullptr;
    return ToyRegistryCall(manager,fn);
}
template<class Visit>
bool VisitToyBranch(void* node,void* head,unsigned depth,unsigned& left,const Visit& visit){
    if(node==head)return true;
    if(!node||depth>48||!left||Value<BYTE>(node,0x15))return false;
    --left;
    visit(Value<void*>(node,0x10),Value<unsigned>(node,0xC));
    return VisitToyBranch(Value<void*>(node),head,depth+1,left,visit)&&
           VisitToyBranch(Value<void*>(node,8),head,depth+1,left,visit);
}
void RefreshToySupports(const TuneSettings& settings){
    static ULONGLONG due=0;
    const auto now=GetTickCount64();
    if(now<due)return;
    due=now+100;
    bool active=*ToyModPath()||settings.toyVehiclePercent[0]!=100||
        settings.toyVehiclePercent[2]!=100||settings.toyVehiclePercent[3]!=100;
    std::unordered_map<void*,ToyContact> measured;
    if(active&&ToyModMask()){
        // BF2's soldier solver holds ObjectManager's transient list of nearby
        // objects. Sample on the game clock before physics starts using it.
        void* head=Value<void*>(ToyRegistry(),4);
        if(head&&Value<BYTE>(head,0x15)){
            unsigned budget=65536;
            auto sample=[&](void* obj,unsigned id){
                if(Value<void*>(obj)!=game+0x4F2430||Value<void*>(obj,0x28)||(Value<unsigned>(obj,4)&1))return;
                void* definition=Value<void*>(obj,0x14);
                char name[80]{};
                if(!VehicleName(definition,name))return;
                int group=ToyGroup(name);
                if(group<0||group==1)return;
                const float baked=ToyProfileScale(name);
                if(std::abs(settings.toyVehiclePercent[group]*.01f-baked)<.0001f)return;
                Mat pose{};
                if(Read(obj,0x88,pose)&&Rigid(pose))
                    measured.emplace(obj,SampleToySupport(obj,definition,id,pose,baked));
            };
            if(!VisitToyBranch(Value<void*>(head,4),head,0,budget,sample))measured.clear();
        }
    }
    if(measured.empty()&&toyContacts.empty())return;
    AcquireSRWLockExclusive(&toyContactLock);
    toyContacts.swap(measured);
    ReleaseSRWLockExclusive(&toyContactLock);
}
void RefreshToyVehicles(){
    const auto settings=Tuning();
    bool changed=false,active=false;
    for(unsigned g=0;g<4;++g){
        const float size=settings.toyVehiclePercent[g]*.01f;
        changed|=size!=toyRequested[g];toyRequested[g]=size;active|=size!=1.f;
    }
    float next=settings.toyOtherPercent*.01f;
    changed|=next!=toyInfantry;toyInfantry=next;
    active|=next!=1.f||*ToyModPath();
    if(!active||!ToyModMask()){
        toyOwners.clear();
        return;
    }
    static ULONGLONG due=0;
    const auto now=GetTickCount64();
    void* local=Soldier();
    changed|=local!=toyLocal;toyLocal=local;
    if(!changed&&now<due)return;
    due=now+200;
    toyOwners.clear();
    void* registry=ToyRegistry();
    void* head=Value<void*>(registry,4);
    if(!head||!Value<BYTE>(head,0x15))return;
    toySeats.clear();
    void* controlled[256]{};unsigned actorCount=0;
    void* manager=Class("PlayerManager");
    const auto getPlayer=Value<void*>(Value<void*>(manager),8*4);
    if(getPlayer==game+0xD8020){
        using ByIndex=void*(__thiscall*)(void*,int);
        for(int id=0;id<256;++id){
            void* player=reinterpret_cast<ByIndex>(getPlayer)(manager,id);
            void* soldier=Value<void*>(Value<void*>(player,0xCC),4);
            void* seat=Value<void*>(Value<void*>(player,0x80),4);
            if(!soldier||soldier==local||Value<void*>(soldier)!=game+0x4E80F8)continue;
            controlled[actorCount++]=soldier;
            if(seat&&soldier!=seat&&Value<void*>(seat)==game+0x4F2430)toySeats[soldier]=seat;
        }
    }
    unsigned remaining=65536;
    if(!VisitToyBranch(Value<void*>(head,4),head,0,remaining,[](void* obj,unsigned){IndexToyObject(obj);})){toyOwners.clear();return;}
    for(unsigned i=0;i<actorCount;++i)IndexToyObject(controlled[i]);
    static size_t lastCount=0;static ULONGLONG lastReport=0;
    if(changed||(lastCount!=toyOwners.size()&&now>=lastReport+5000)){
        unsigned soldiers=0,hulls=0;
        for(const auto& entry:toyOwners)if(entry.second.object==entry.second.root){
            if(entry.second.group<0)++soldiers;else ++hulls;
        }
        Log("TOY5 scene objects=%u meshes=%u hulls=%u footSoldiers=%u size=%.0f/%.0f/%.0f/%.0f infantry=%.0f",
            65536-remaining,(unsigned)toyOwners.size(),hulls,soldiers,100*toyRequested[0],100*toyRequested[1],100*toyRequested[2],100*toyRequested[3],100*toyInfantry);
        lastReport=now;lastCount=toyOwners.size();
    }
}
bool ToyMeshFrame(void* mesh,ToySoldiers::Frame& frame,int& group){
    const auto found=toyOwners.find(mesh);
    if(found==toyOwners.end())return false;
    const auto& entry=found->second;
    if(entry.object==toyLocal||entry.root==toyLocal||Value<void*>(entry.object,0x38)!=mesh||
       Value<void*>(entry.root,0x14)!=entry.definition||(Value<unsigned>(entry.root,4)&1))return false;
    group=entry.group;
    frame.size=group<0?toyInfantry:toyRequested[group]/entry.baked;
    if(std::abs(frame.size-1.f)<.0001f)return false;
    Mat pose{};
    if(!Read(entry.root,0x88,pose)||!Rigid(pose))return false;
    frame.feet=Position(pose);
    if(group<0)frame.feet.y-=1.f;
    else frame=ToyHullFrame(entry.root,pose,group,entry.baked,frame.size);
    return true;
}
