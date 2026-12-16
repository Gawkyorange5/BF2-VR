// Use a private instance when the eyes need a different model. The occupied
// vehicle keeps its own camera and supplies the animated part transforms.
struct CabinBounds {int part;Vec low,high;};
struct CabinGlass {int geometry,lod,count,index;unsigned vertices,triangles;};
struct CabinModel {const char* name;const char* label;int mod,worldGeometry,box,boxes,glass,glasses;};
#include "VehicleCameraAssets.inl"
const CabinModel* FindCabinModel(const char* name){
    const int mod=NativeOpticMod();
    for(const auto& m:cabinModels)if(m.mod==mod&&!strcmp(name,m.name))return &m;
    return nullptr;
}
const char* CameraModelLabel(const char* name){
    const auto* model=FindCabinModel(name);return model?model->label:name;
}
const CabinModel* cabinModel=nullptr;
void* customRootMesh=nullptr;
void* customCabinDriver=nullptr;
struct ExteriorMesh {
    void* instance=nullptr;
    Mat world{};
    std::vector<Mat> bones;
};
std::map<std::pair<void*,int>,ExteriorMesh> exteriorMeshes;
ExteriorMesh* exteriorMesh=nullptr;
bool exteriorSubmitted=false;
bool keepNativeCabin=false;
// The renderer points a bundled part at its owner's cached world matrix.
// Physics can advance the hull before BF2 refreshes all those matrices.
// Resolve the live attachment chain once per eye pair and give both the
// native cabin and the exterior instance the same pose.
struct OccupiedBundle {
    void* owner=nullptr;
    unsigned stamp=0;
    std::vector<Mat> matrices;
#ifdef BF2VR_ROAD_SEAT_QA
    std::vector<Mat> sampled;
#endif
};
std::map<void*,void*> occupiedParts;
std::map<void*,OccupiedBundle> occupiedBundles;
VehicleSample occupiedSample{};
unsigned occupiedStamp=0;
void IndexOccupiedParts(void* node,unsigned depth,unsigned& budget){
    if(!budget||depth>32||!VehicleObject(node))return;
    --budget;
    if(Value<void*>(node)==game+0x4E80F8)return; // seated soldiers own a separate animated kit
    occupiedParts[static_cast<BYTE*>(node)+0x88]=node;
    void* mesh=Value<void*>(node,0x38);
    if(Value<void*>(mesh)==render+0x21B350)occupiedBundles[mesh].owner=node;
    for(void* child=Value<void*>(node,0x30);child&&budget;){
        if(Value<void*>(child,0x28)!=node)break;
        void* next=Value<void*>(child,0x2C);--budget;
        IndexOccupiedParts(child,depth+1,budget);
        if(next==child)break;child=next;
    }
}
void BeginOccupiedPose(){
    ++occupiedStamp;
    const VehicleSample sample=customPair?cameraVehicle:vehicleSample;
    if((!customPair&&!vehicleViewValid)||!gearProfile||shellPairActive||helmet.active){
        occupiedSample={};return;
    }
    static ULONGLONG next=0;
    const auto now=GetTickCount64();
    if(!SameVehicle(sample,occupiedSample)||now>=next){
        occupiedParts.clear();occupiedBundles.clear();
        unsigned budget=2048;IndexOccupiedParts(sample.root,0,budget);next=now+1000;
    }
    occupiedSample=sample;
}
const std::vector<Mat>* OccupiedPalette(void* mesh){
    if(!occupiedSample.root)return nullptr;
    auto it=occupiedBundles.find(mesh);
    if(it==occupiedBundles.end()||Value<void*>(it->second.owner,0x38)!=mesh)return nullptr;
    auto& bundle=it->second;
    if(bundle.stamp==occupiedStamp)return &bundle.matrices;
    const int parts=Value<int>(Value<void*>(mesh,0x258),0x120);
    void* palette=Value<void*>(mesh,0x25C);
    const auto bound=toyDraws.find(mesh);
    if(bound!=toyDraws.end()&&bound->second.replacement==palette&&palette)palette=bound->second.original;
    if(!palette||parts<1||parts>512)return nullptr;
    const auto& s=occupiedSample;
    const auto scale=ToyHullFrame(s.root,s.world,s.toyGroup,s.bakedSize,s.drawRatio);
    bundle.matrices.resize(parts);
#ifdef BF2VR_ROAD_SEAT_QA
    bundle.sampled.resize(parts);
#endif
    for(int i=0;i<parts;++i){
        void* matrix=Value<void*>(palette,i*4);
        if(i==1&&matrix==render+0x247B60){
            std::fill(bundle.matrices.begin()+1,bundle.matrices.end(),bundle.matrices.front());break;
        }
        Mat native{};
        if(!Read(matrix,0,native)){if(!i)return nullptr;bundle.matrices[i]=bundle.matrices[0];continue;}
#ifdef BF2VR_ROAD_SEAT_QA
        bundle.sampled[i]=native;
#endif
        const auto part=occupiedParts.find(matrix);
        Mat pose=native;
        // Only reconstruct rigid BF2 object transforms. Preserve animated
        // deformations, hidden zero-scale parts and third-party palettes.
        float size=1;
        if(part!=occupiedParts.end()&&VehicleFrame(pose,size)&&NativeAttachmentWorld(part->second,s,pose)){
            for(int axis=0;axis<3;++axis)for(int k=0;k<3;++k)pose.m[axis][k]*=size;
        }else pose=native;
        bundle.matrices[i]=scale.Mesh(pose);
    }
    bundle.stamp=occupiedStamp;return &bundle.matrices;
}
const std::vector<Mat>* OccupiedDrawPalette(void* mesh){
    return eyeActive&&!scopePass?OccupiedPalette(mesh):nullptr;
}
void ReleaseCabinMeshes(){
    exteriorMesh=nullptr;customRootMesh=nullptr;customCabinDriver=nullptr;
    for(auto& entry:exteriorMeshes){
        auto instance=entry.second.instance;
        if(!instance)continue;
        auto definition=entry.first.first;
        reinterpret_cast<NativeRef>(Value<void*>(Value<void*>(instance),8))(instance);
        reinterpret_cast<NativeRef>(Value<void*>(Value<void*>(definition),8))(definition);
    }
    exteriorMeshes.clear();
}
void* CabinDriverToHide(){
    return customPair&&eyeActive&&!scopePass&&!exteriorEye&&Value<void*>(customCabinDriver)==render+0x221410&&
           Value<int>(customCabinDriver,0x3C)==1?customCabinDriver:nullptr;
}
void PrepareCabin(){
    exteriorMesh=nullptr;customRootMesh=nullptr;customCabinDriver=nullptr;cabinModel=nullptr;
    BeginOccupiedPose();
    if(!customPair||!gearProfile||shellPairActive||helmet.active)return;
    static std::string lastName;static const CabinModel* found=nullptr;
    if(lastName!=cameraView.model){
        lastName=cameraView.model;found=FindCabinModel(lastName.c_str());
    }
    cabinModel=found;
    customCabinDriver=Value<void*>(cameraVehicle.owner,0x38);
    void* mesh=Value<void*>(cameraVehicle.root,0x38);
    if(Value<void*>(mesh)!=render+0x21B350)return;
    customRootMesh=mesh;
}
void PrepareCabinGeometry(bool outside){
    exteriorMesh=nullptr;keepNativeCabin=false;
    void* mesh=customRootMesh;
    if(!customPair||!mesh)return;
    void* def=Value<void*>(mesh,0x258);
    const int parts=Value<int>(def,0x120);
    if(Value<void*>(def)!=render+0x21A760||parts<1||parts>512)return;
    const auto first=Value<uintptr_t>(def,0x114),end=Value<uintptr_t>(def,0x118);
    if(!first||end<=first||end-first>1024||(end-first)%32)return;
    const int worldGeometry=cabinModel?cabinModel->worldGeometry:int(end-first>=64);
    const int nativeGeometry=Value<int>(mesh,0x28C);
    // The tank's first-person model is a viewing port. An edited view uses
    // the full hull even at zero offset. Keep actual cabin instruments in
    // vehicles that have a separate interior.
    bool port=false;
    if(cabinModel&&AimedSeat(cameraVehicle.role)){
        for(const auto& profile:mountedProfiles)if(!profile.stationary&&!strcmp(cabinModel->name,profile.name)){port=true;break;}
    }
    const bool needsInterior=!outside&&!port&&cameraView.mode>=3&&nativeGeometry==worldGeometry&&worldGeometry!=0;
    const int geo=needsInterior?0:worldGeometry;
    keepNativeCabin=!outside&&!port&&geo!=nativeGeometry;
    if(geo<0||geo>=int((end-first)/32))return;
    const auto key=std::make_pair(def,geo);
    auto it=exteriorMeshes.find(key);
    if(it==exteriorMeshes.end()){
        if(exteriorMeshes.size()>=256)return;
        auto& copy=exteriorMeshes[key];
        reinterpret_cast<NativeRef>(Value<void*>(Value<void*>(def),0))(def);
        copy.instance=reinterpret_cast<MeshFactory>(render+0xE96E0)(def);
        if(!copy.instance){
            reinterpret_cast<NativeRef>(Value<void*>(Value<void*>(def),8))(def);
            exteriorMeshes.erase(key);return;
        }
        copy.bones.resize(parts);
        reinterpret_cast<MeshPart>(render+0x104F90)(copy.instance,geo);
        reinterpret_cast<MeshOpacity>(render+0x1077F0)(copy.instance,1.f);
        it=exteriorMeshes.find(key);
    }
    auto& copy=it->second;
    if(!copy.instance||Value<int>(copy.instance,0x28C)!=geo||copy.bones.size()!=size_t(parts))return;
    const auto* palette=OccupiedPalette(mesh);
    if(!palette||palette->size()!=copy.bones.size())return;
    std::copy(palette->begin(),palette->end(),copy.bones.begin());
    copy.world=copy.bones.front();
    reinterpret_cast<MeshWorld>(render+0x104390)(copy.instance,&copy.world);
    reinterpret_cast<MeshBones>(render+0x1043E0)(copy.instance,copy.bones.data(),parts);
    exteriorMesh=&copy;
}
bool CabinOutside(Vec eye){
    if(!customPair||!customRootMesh)return false;
    const float size=cameraVehicle.toySize;
    if(size<=0||(cameraView.mode<3&&Length(Sub(eye,Position(vehicleBase)))<.045f*size))return false;
    if(!cabinModel||!cabinModel->boxes)return true;
    const auto* palette=OccupiedPalette(customRootMesh);
    if(!palette)return false;
    for(int i=0;i<cabinModel->boxes;++i){
        auto& box=cabinBounds[cabinModel->box+i];Mat basis;
        if(box.part<0||size_t(box.part)>=palette->size())continue;
        basis=(*palette)[box.part];if(!VehicleFrame(basis))continue;
        const Vec local=Scale(Point(eye,Inverse(basis)),1.f/size);
        if(local.x>=box.low.x&&local.x<=box.high.x&&local.y>=box.low.y&&local.y<=box.high.y&&local.z>=box.low.z&&local.z<=box.high.z)return false;
    }
    return true;
}
void SubmitCabinExterior(unsigned a,unsigned b,unsigned c){
    if(!customPair||!exteriorMesh||exteriorSubmitted||scopePass)return;
    exteriorSubmitted=true;
    const DWORD stale=0xffffffff;Copy(static_cast<BYTE*>(exteriorMesh->instance)+0x20,&stale,4);
    originalBundlePrepare(exteriorMesh->instance,a,b,c);
}
bool SkipCabinGlass(void* packet){
    if(!eyeActive||scopePass||!customPair||exteriorEye||!cabinModel||!customRootMesh||shellPairActive)return false;
    void* visible=customRootMesh;
    const auto owner=Value<void*>(packet,0x118);
    if(exteriorMesh&&owner==static_cast<BYTE*>(exteriorMesh->instance)+0x34)visible=exteriorMesh->instance;
    else if(owner!=static_cast<BYTE*>(visible)+0x34)return false;
    int geo=Value<int>(visible,0x28C),lod=Value<int>(visible,0x290);
    void* list=Value<void*>(visible,0x288);
    const auto beg=Value<uintptr_t>(list,4),end=Value<uintptr_t>(list,8);
    for(int i=0;i<cabinModel->glasses;++i){
        auto& g=cabinGlass[cabinModel->glass+i];
        if(geo!=g.geometry||lod!=g.lod||end-beg!=size_t(g.count)*4||!beg)continue;
        void* material=Value<void*>(reinterpret_cast<void*>(beg),4*g.index);
        if(material&&Value<void*>(packet)==material&&Value<void*>(material)==render+0x21A6CC&&
           Value<unsigned>(material,0x170)==g.vertices&&Value<unsigned>(material,0x16C)==g.triangles)return true;
    }
    return false;
}

