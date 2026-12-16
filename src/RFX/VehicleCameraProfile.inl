VehicleCameras::View cameraView{};
VehicleCameras::Placement savedCamera{};
void* cameraSeat=nullptr;
void* cameraRegistration=nullptr;
std::string cameraKey,cameraSection,cameraFile;
bool customPair=false, exteriorEye=false;
Mat customBase{},customAttachment{};
VehicleSample cameraVehicle{};
const char* CameraModelLabel(const char* name);

bool SameCamera(const VehicleCameras::View& a,const VehicleCameras::View& b){
    return a.model[0]&&a.slot==b.slot&&a.mode==b.mode&&!strcmp(a.model,b.model)&&!strcmp(a.seat,b.seat)&&!strcmp(a.camera,b.camera);
}
void ClearCameraOwner(){
    cameraView={};savedCamera={};cameraSeat=nullptr;cameraRegistration=nullptr;customPair=false;
}
void IdentifyCamera(const VehicleSample& s){
    if(s.remoteCamera||Value<void*>(s.seat,0x154)!=game+0x4F22B8){ClearCameraOwner();return;}
    // The native selected camera interface is the same one used by the seat registry.
    void* iface=nullptr;
    if(Value<unsigned>(s.seat,0x180)){
        auto get=Value<void*(__thiscall*)(void*)>(game,0x4F22B8+0x44);
        if(reinterpret_cast<BYTE*>(get)!=game+0x1F6540){ClearCameraOwner();return;}
        iface=get(static_cast<BYTE*>(s.seat)+0x154);
    }
    int mode=-1;
    if(iface){
        auto current=Value<int(__thiscall*)(void*)>(Value<void*>(iface),0x1C);
        if(Code(reinterpret_cast<void*>(current),(HMODULE)game)){
            const int result=current(iface);if(result>=0&&result<8)mode=result;
        }
    }
    if(cameraSeat==s.seat&&cameraRegistration==iface&&cameraView.mode==mode&&cameraView.model[0]&&!strcmp(cameraView.seat,s.name))return;
    VehicleCameras::View view{};
    view.mode=mode;
    if(!VehicleTemplateName(Value<void*>(s.root,0x14),view.model)){ClearCameraOwner();return;}
    strcpy_s(view.seat,s.name);
    strncpy_s(view.modelLabel,CameraModelLabel(view.model),_TRUNCATE);
    if(s.seat==s.root)strcpy_s(view.seatLabel,s.aircraft?"Pilot":"Driver");
    else{
        const size_t prefix=strlen(view.model);
        const char* seat=!strncmp(s.name,view.model,prefix)&&s.name[prefix]=='_'?s.name+prefix+1:s.name;
        if(!strcmp(seat,"cupolabase"))seat="Gunner";
        strncpy_s(view.seatLabel,seat,_TRUNCATE);
        for(char& ch:view.seatLabel)if(ch=='_')ch=' ';
        if(view.seatLabel[0]>='a'&&view.seatLabel[0]<='z')view.seatLabel[0]-='a'-'A';
    }
    strcpy_s(view.camera,"Seat view");
    if(iface){
        const auto query=Value<void*(__thiscall*)(void*,unsigned)>(Value<void*>(iface),0x0C);
        if(!Code(reinterpret_cast<void*>(query),(HMODULE)game)){ClearCameraOwner();return;}
        void* object=query(iface,Value<unsigned>(game,0x51C16C));
        VehicleTemplateName(Value<void*>(object,0x14),view.camera);
        if(!view.camera[0])strcpy_s(view.camera,"Seat view");
        void* head=Value<void*>(s.seat,0x17C);
        void* nodes[32]={Value<void*>(head,4)};unsigned queued=1;
        for(unsigned n=0;queued&&n<64;++n){
            void* node=nodes[--queued];if(!node||node==head)continue;
            if(Value<void*>(node,16)==iface){view.slot=Value<int>(node,12);break;}
            if(queued>29)break;
            nodes[queued++]=Value<void*>(node);nodes[queued++]=Value<void*>(node,8);
        }
    }
    cameraSeat=s.seat;cameraRegistration=iface;
    cameraKey=std::string(view.model)+"/"+view.seat+"/"+std::to_string(view.slot)+"/"+view.camera+"/"+std::to_string(mode);
    cameraSection="vehicle_camera_"+Atmosphere::Installed().mod;
    cameraFile=std::string(GamePath())+"vr_stereo.ini";
    char data[192]{};int enabled=0,level=0;auto& p=view.placement;auto& v=p.value;
    GetPrivateProfileStringA(cameraSection.c_str(),cameraKey.c_str(),"",data,sizeof(data),cameraFile.c_str());
    if(sscanf_s(data,"%d %d %f %f %f %f %f %f",&enabled,&level,&v[0],&v[1],&v[2],&v[3],&v[4],&v[5])==8){
        p.enabled=enabled==1;p.level=level==1;
        for(int i=0;i<6;++i)if(!std::isfinite(v[i])||std::abs(v[i])>(i<3?100.f:360.f)){p={};break;}
    }else p={};
    cameraView=view;savedCamera=p;
}
bool LiveCamera(const VehicleCameras::View& view){
    return SameCamera(view,cameraView)&&cameraSeat&&RoadControlled(Player())==cameraSeat&&LocalAlive();
}
void PrepareCustomView(const VehicleSample& s,const Mat& base){
    customPair=cameraView.placement.enabled&&Rigid(base);
    if(!customPair)return;
    cameraVehicle=s;
    customAttachment=s.world;
    Mat origin=base;
    if(s.seat!=s.root){
        Mat occupied;
        if(NativeAttachmentWorld(s.seat,s,occupied))customAttachment=occupied;
    }
    // In mounted seats the camera's own moving parent can be the elevating barrel.
    if(cameraRegistration){
        void* eye=RoadSeatCamera(s.seat);
        Mat mount;
        void* parent=Value<void*>(eye,0x28);
        if(parent&&parent!=s.root&&NativeAttachmentWorld(parent,s,mount))customAttachment=mount;
        // Keep the native look direction. Its cached eye position can be a
        // simulation tick behind a turret or camera spring while accelerating.
        // Chase, remote and detached views have independent camera positions.
        if(cameraView.mode>=0&&cameraView.mode<=1&&AimedSeat(s.role)&&!s.remoteCamera&&
           AttachedVehicleWorld(eye,s,mount))
            SetPosition(origin,Position(mount));
    }
    customBase=VehicleCameras::Display(cameraView.placement,origin,customAttachment,s.world,s.toySize);
    customPair=Rigid(customBase);
}

