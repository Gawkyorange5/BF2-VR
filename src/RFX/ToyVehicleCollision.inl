// BF2 collects all swept-sphere hits before applying impulses and run-over
// damage. Query its original triangles in authored coordinates and convert
// only this sphere's new contacts back to world metres before that response.
bool SniperOffline();
struct ToyContactPair {
    void* mesh;
    ToySoldiers::Frame vehicle;
    float soldierSize,feetY;
};
thread_local const ToyContactPair* currentToyPair=nullptr;
thread_local void* crushSoldier=nullptr;
using CrushCheck=void(__thiscall*)(void*);
CrushCheck nativeCrushCheck=nullptr;
using SoldierMeshCheck=float(__thiscall*)(void*,void*,void*,float,float,bool);
SoldierMeshCheck nativeSoldierMesh=nullptr;
template<class T> struct ToyHitList {
    void* allocator;
    T *first,*end,*capacity;
    size_t size() const {return first?static_cast<size_t>(end-first):0;}
};
using SphereContacts=bool(__thiscall*)(void*,int,bool,const Mat*,const Mat*,const Vec*,const Vec*,float,
    ToyHitList<Vec>*,ToyHitList<Vec>*,ToyHitList<float>*,ToyHitList<float>*,void*);
SphereContacts nativeSphereContacts=nullptr;

bool GetToyContactPair(void* soldier,void* part,ToyContactPair& pair){
    void* root=part;
    for(unsigned n=0;n<32&&root;++n){
        void* parent=Value<void*>(root,0x28);
        if(!parent)break;
        root=parent;
    }
    if(Value<void*>(root)!=game+0x4F2430||!SniperOffline())return false;
    char name[80]{};
    void* definition=Value<void*>(root,0x14);
    if(!VehicleName(definition,name))return false;
    const int group=ToyGroup(name);
    if(group<0)return false;
    const auto settings=Tuning();
    pair.soldierSize=soldier==Soldier()?LocalToySize():settings.toyOtherPercent*.01f;
    const float baked=ToyProfileScale(name);
    const float ratio=settings.toyVehiclePercent[group]*.01f/baked;
    if(std::abs(ratio-1.f)<.0001f&&std::abs(pair.soldierSize-1.f)<.0001f)return false;
    Mat rootPose{},soldierPose{};
    if(!Read(root,0x88,rootPose)||!Rigid(rootPose)||!Read(soldier,0x88,soldierPose)||!Rigid(soldierPose))return false;
    pair.vehicle=ToyHullFrame(root,rootPose,group,baked,ratio);
    pair.feetY=Position(soldierPose).y-1.f;
    pair.mesh=Value<void*>(part,0x40);
    return pair.mesh&&Value<void*>(pair.mesh)==game+0x5174D8;
}
float __fastcall ToySoldierMeshCheck(void* self,void*,void* soldier,void* part,float dt,float scale,bool faceNormals){
    ToyContactPair pair{};
    const auto* previous=currentToyPair;
    currentToyPair=GetToyContactPair(soldier,part,pair)?&pair:nullptr;
    float result=nativeSoldierMesh(self,soldier,part,dt,scale,faceNormals);
    currentToyPair=previous;
    return result;
}
void __fastcall ToyCrushCheck(void* physics,void*){
    void* previous=crushSoldier;
    crushSoldier=Value<void*>(physics,0x18);
    nativeCrushCheck(physics);
    crushSoldier=previous;
}
bool __fastcall ToySphereContacts(void* mesh,void*,int layer,bool bothSides,const Mat* world,const Mat* inverse,
    const Vec* from,const Vec* motion,float radius,ToyHitList<Vec>* normals,ToyHitList<Vec>* points,
    ToyHitList<float>* depths,ToyHitList<float>* travels,void* materials){
    const auto caller=_ReturnAddress();
    const auto* pair=caller==game+0x2EE99B?currentToyPair:nullptr;
    ToyContactPair crush{};
    // BF2 makes a separate stationary sphere query before awarding run-over
    // damage. getAbsoluteTransformation returns the component's embedded matrix.
    if(caller==game+0x2EE2BE&&layer==2&&crushSoldier&&world){
        auto part=reinterpret_cast<const BYTE*>(world)-0x88;
        if(Value<void*>(part,0x40)==mesh&&GetToyContactPair(crushSoldier,const_cast<BYTE*>(part),crush))
            pair=&crush;
    }
    if(!pair||pair->mesh!=mesh||layer!=2){
        return nativeSphereContacts(mesh,layer,bothSides,world,inverse,from,motion,radius,normals,points,depths,travels,materials);
    }
    const auto& frame=pair->vehicle;
    const auto sweep=ToySoldiers::VehicleContactSweep(frame,pair->soldierSize,pair->feetY,
        *from,*motion,radius,caller==game+0x2EE99B?Value<float>(Value<void*>(game,0x608A34)):0.f);
    const size_t p=points->size(),d=depths->size(),t=travels->size();
    const bool hit=nativeSphereContacts(mesh,layer,bothSides,world,inverse,&sweep.from,&sweep.motion,sweep.radius,
        normals,points,depths,travels,materials);
#ifdef BF2VR_TOY_CONTACT_QA
    static ULONGLONG report=0;
    if(std::abs(frame.feet.x+324.f)<10&&std::abs(frame.feet.z+258.f)<17&&(GetTickCount64()>report||hit)){
        Log("QA sphere crush=%d veh=%.2f foot=%.2f pivot=%.3f/%.3f/%.3f from=%.3f/%.3f/%.3f r=%.3f new=%u",
            caller==game+0x2EE2BE,frame.size,pair->soldierSize,frame.feet.x,frame.feet.y,frame.feet.z,
            from->x,from->y,from->z,radius,(unsigned)(depths->size()-d));
        report=GetTickCount64()+100;
    }
#endif
    for(size_t i=p;i<points->size();++i)
        points->first[i]=Add(frame.feet,Scale(Sub(points->first[i],frame.feet),frame.size));
    for(size_t i=d;i<depths->size();++i)depths->first[i]*=frame.size;
    for(size_t i=t;i<travels->size();++i)travels->first[i]*=frame.size;
    return hit;
}
bool InstallToyVehicleCollision(){
    const BYTE check[]={0x55,0x8B,0xEC,0x81,0xEC,0xA8,0x01,0,0};
    const BYTE crush[]={0x55,0x8B,0xEC,0x81,0xEC,0xBC,0x00,0,0};
    const BYTE sphere[]={0x55,0x8B,0xEC,0x8B,0x45,0x34};
    const BYTE call[]={0xFF,0x52,0x60};
    const BYTE crushCall[]={0xFF,0x50,0x60};
    const BYTE matrixResult[]={0x8D,0x86,0x88,0,0,0,0x5E,0xC3};
    if(!Match(game+0x2EE040,crush,sizeof(crush))||!Match(game+0x2EE2BB,crushCall,sizeof(crushCall))||
       !Match(game+0x31DB84,matrixResult,sizeof(matrixResult))||
       !Match(game+0x2EE4D0,check,sizeof(check))||!Match(game+0x2EE998,call,sizeof(call))||
       Value<void*>(game,0x5174D8+0x60)!=game+0x2E9AA0||
       !Match(game+0x2E9AA0,sphere,sizeof(sphere)))return false;
    if(!Jump(game+0x2E9AA0,sphere,sizeof(sphere),(void*)&ToySphereContacts,(void**)&nativeSphereContacts))return false;
    if(!Jump(game+0x2EE040,crush,sizeof(crush),(void*)&ToyCrushCheck,(void**)&nativeCrushCheck))return false;
    return Jump(game+0x2EE4D0,check,sizeof(check),(void*)&ToySoldierMeshCheck,(void**)&nativeSoldierMesh);
}
