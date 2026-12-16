// Integrated-client regression. Compiled only into the isolated QA runtime.
LONG RoadFault(EXCEPTION_POINTERS* failure){
    auto& r=*failure->ContextRecord;
    Log("ROADQA exception pc=%p game=%p ecx=%x eax=%x esp=%x",r.Eip,game,r.Ecx,r.Eax,r.Esp);
    if(r.Eip==reinterpret_cast<std::uintptr_t>(game)+0x1962E7){
        void* object=reinterpret_cast<void*>(r.Ebx);void* parent=Value<void*>(object,0x28);
        void* container=Value<void*>(reinterpret_cast<void*>(r.Ebp-8));
        char containerName[80]{},objectName[80]{},parentName[80]{};
        VehicleTemplateName(Value<void*>(container,0x14),containerName);
        VehicleTemplateName(Value<void*>(object,0x14),objectName);VehicleTemplateName(Value<void*>(parent,0x14),parentName);
        Log("ROADQA existing attachment %p %s parent=%p %s container=%p %s return=%p alive=%d",object,objectName,
            parent,parentName,container,containerName,Value<void*>(reinterpret_cast<void*>(r.Ebp),4),LocalAlive());
        Log("ROADQA kit parent=%p local soldier=%p current seat=%p",Value<void*>(container,0x28),Soldier(),RoadControlled(Player()));
        auto frame=r.Ebp;
        for(int i=0;i<12&&frame>=r.Esp&&frame-r.Esp<0x10000;++i){
            auto next=Value<DWORD>(reinterpret_cast<void*>(frame));
            Log("ROADQA stack %d caller=%p",i,Value<void*>(reinterpret_cast<void*>(frame),4));
            if(next<=frame)break;frame=next;
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
LONG CALLBACK RoadQaBreakpoint(EXCEPTION_POINTERS* failure){
    if(failure->ExceptionRecord->ExceptionCode==EXCEPTION_BREAKPOINT)
        return RoadFault(failure);
    if(failure->ExceptionRecord->ExceptionCode==EXCEPTION_ACCESS_VIOLATION||
       failure->ExceptionRecord->ExceptionCode==EXCEPTION_ILLEGAL_INSTRUCTION){
        auto& r=*failure->ContextRecord;
        static DWORD reported[12]{};static unsigned count=0;
        if(count>=12)return EXCEPTION_CONTINUE_SEARCH;
        for(unsigned i=0;i<count;++i)if(reported[i]==r.Eip)return EXCEPTION_CONTINUE_SEARCH;
        reported[count++]=r.Eip;
        HMODULE module=nullptr;char path[MAX_PATH]{};
        if(GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                             reinterpret_cast<LPCSTR>(r.Eip),&module))GetModuleFileNameA(module,path,MAX_PATH);
        Log("ROADQA AV module=%s offset=%x address=%p eax=%x ecx=%x edx=%x edi=%x esi=%x ebx=%x ebp=%x esp=%x",
            path,r.Eip-reinterpret_cast<DWORD>(module),failure->ExceptionRecord->ExceptionInformation[1],
            r.Eax,r.Ecx,r.Edx,r.Edi,r.Esi,r.Ebx,r.Ebp,r.Esp);
        auto frame=r.Ebp;
        for(int i=0;i<12&&frame>=r.Esp&&frame-r.Esp<0x10000;++i){
            const auto caller=Value<BYTE*>(reinterpret_cast<void*>(frame),4);
            HMODULE mod=nullptr;char file[MAX_PATH]{};
            if(GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                reinterpret_cast<LPCSTR>(caller),&mod))GetModuleFileNameA(mod,file,MAX_PATH);
            Log("ROADQA caller %d %p module=%s rva=%x",i,caller,file,reinterpret_cast<DWORD>(caller)-reinterpret_cast<DWORD>(mod));
            const auto next=Value<DWORD>(reinterpret_cast<void*>(frame));if(next<=frame)break;frame=next;
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
void RoadQaEnter(void* server,void* player,void* seat){
    __try {reinterpret_cast<RoadEnterFn>(game+0xC7920)(server,player,seat,false);}
    __except(RoadFault(GetExceptionInformation())){}
}
void* RoadQaHull(void* part){
    for(unsigned n=0;part&&n<24;++n){
        void* parent=Value<void*>(part,0x28);if(!parent)return part;
        part=parent;
    }
    return nullptr;
}
void RoadSeatTestTick(){
    static const char* const cases[]={"usjep_hmmwv","usjep_hmmwv_codriver","usjep_hmmwv_rear_passenger","jep_paratrooper"};
    static const bool cameraTest=GetEnvironmentVariableW(L"BF2VR_CAMERA_QA",nullptr,0)>0;
    static const bool driveTest=GetEnvironmentVariableW(L"BF2VR_DRIVE_QA",nullptr,0)>0;
    static const bool stockView=GetEnvironmentVariableW(L"BF2VR_WHEEL_STOCK_VIEW",nullptr,0)>0;
    static const char* const drivers[]={"usjep_hmmwv","jep_paratrooper"};
    static Vec driveStart{},driveForward{};
    static float driveDirection=1;
    static bool wheelBaseline=false;
    static Vec wheelContacts[2]{},wheelCenter{};
    static ULONGLONG driveSince=0;
    static float maximumSteer=0;
    static bool oneHand=false,regripped=false;
    static const bool restart=GetEnvironmentVariableW(L"BF2VR_CAMERA_QA_RESTART",nullptr,0)>0;
    static const char* const nativeCameras[]={"ustnk_m1a2","usjep_hmmwv","ustnk_m1a2"};
    static const char* const dzb2Cameras[]={"bf3_abrams","bf3_dpv","bf3_abrams"};
    const auto* cameraCases=NativeOpticMod()==2?dzb2Cameras:nativeCameras;
    static unsigned which=0,step=0,before=0;static ULONGLONG due=0,started=0;
    static int startingRounds=-1;
    static int alternateItem=0;static Runtime::Frame nextGrip{};
    static void* target=nullptr;static bool rejectedGunner=false;
    static void* originalCamera=nullptr;
    static unsigned swap=0;
    static unsigned rounds=0;
    static int cockpitMode=-1;
    static const bool repeated=GetEnvironmentVariableW(L"BF2VR_ROAD_QA_REPEAT",nullptr,0)>0;
    static constexpr int positions[]={2,1,2,1,3,1,4,1};
    static const bool holdStock=GetEnvironmentVariableW(L"BF2VR_ROAD_QA_STOCK",nullptr,0)>0;
    static const bool stockTransfers=GetEnvironmentVariableW(L"BF2VR_ROAD_QA_TRANSFERS_STOCK",nullptr,0)>0;
    static const auto monitor=AddVectoredExceptionHandler(1,RoadQaBreakpoint);
    static void* lastKit=nullptr;static void* lastParent=nullptr;static void* lastRider=nullptr;
    void* rider=Soldier();
    if(rider&&Value<void*>(rider)==game+0x4E80F8){
        void* kit=rider==lastRider?lastKit:nullptr;
        if(!kit||Value<void*>(kit)!=game+0x4E5FB0){
            auto part=Value<void*>(rider,0x30);
            for(int count=0;part&&count<128;++count,part=Value<void*>(part,0x2c))
                if(Value<void*>(part)==game+0x4E5FB0){kit=part;break;}
        }
        void* kitParent=Value<void*>(kit,0x28);
        if(lastKit!=kit||lastParent!=kitParent||rider!=lastRider){
            char name[80]{};VehicleTemplateName(Value<void*>(kit,0x14),name);
            Log("ROADQA kit ownership rider=%p kit=%p %s parent=%p",rider,kit,name,kitParent);
            lastKit=kit;lastParent=kitParent;lastRider=rider;
        }
    }
    if(driveTest&&step&&which<2&&step<=2){
        Runtime::Frame f{};f.valid=f.focused=true;f.origin=1;f.tick=f.id=GetTickCount64();f.head=Yaw(1.5707963f);
        for(auto& h:f.hands){h.gripValid=h.aimValid=h.stickActive=true;h.grip=h.aim=Identity();}
        if(step==2){
            VehicleSample s{};Mat wheel;
            if(driving.ready&&vehicleViewValid&&vehicleSample.seat==target&&(stockView||customPair)&&ReadVehicle(s)&&AttachedVehicleWorld(driving.wheel,s,wheel)){
                if(!wheelBaseline){
                    const Mat local=Mul(wheel,Inverse(s.world));
                    wheelCenter=Position(local);
                    for(int h=0;h<2;++h){
                        Vec socket=driving.contact[h];const float radius=std::hypot(socket.x,socket.y);
                        socket.x=(h?1.f:-1.f)*radius*.707107f;socket.y=radius*.707107f;
                        wheelContacts[h]=Point(socket,local);
                    }
                    wheelBaseline=true;
                }
                const float angle=.16f*DrivingControls::Bound(float(f.tick-driveSince)/800.f-.4f,0.f,1.f);
                const Mat cameraInHull=Mul(customPair?customBase:vehicleBase,Inverse(vehicleSample.world));
                for(int h=0;h<2;++h){
                    const Vec v=Sub(wheelContacts[h],wheelCenter);
                    const auto elapsed=f.tick-driveSince;
                    const float turn=angle+(h==0&&elapsed>=2300?.45f:0.f);
                    const Vec rotated=Add(Add(Scale(v,std::cos(turn)),Scale(Cross(driving.axis,v),std::sin(turn))),
                                          Scale(driving.axis,Dot(driving.axis,v)*(1.f-std::cos(turn))));
                    const Vec rel=Scale(Point(Add(wheelCenter,rotated),Inverse(cameraInHull)),1.f/Config().units);
                    SetPosition(f.hands[h].grip,Point(rel,reference));
                    f.hands[h].squeeze=h==0&&elapsed>=1850&&elapsed<2350?0.f:.9f;
                }
            }
            if(Tuning().immersiveDriving&&Tuning().drivingThrottle<.5f)f.hands[driveDirection>0?1:0].trigger=1;
            else f.hands[0].stickY=driveDirection;
            if(!Tuning().immersiveDriving)f.hands[0].stickX=.55f;
        }
        memcpy(roadQaHands,f.hands,sizeof(roadQaHands));
        bool forward=false,horn=false;UpdateDriving(f,true,false,forward,horn);
        if(step==2&&Tuning().immersiveDriving){
            const auto elapsed=f.tick-driveSince;
            if(elapsed>1900&&elapsed<2300&&!driving.control.hands[0].held&&driving.control.hands[1].held)oneHand=true;
            if(elapsed>2400&&oneHand&&driving.control.hands[0].held&&driving.control.hands[1].held)regripped=true;
        }
        if(step==2)maximumSteer=std::max(maximumSteer,std::abs(driving.control.steer));
    }
    if(!driveTest&&!cameraTest&&step==3)RoadWeaponTrigger(true,true);
    if(!cameraTest&&step==5){
        bool consumed=false;const bool saved=referenceValid;referenceValid=true;
        nextGrip.tick=GetTickCount64();UpdateBodySlots(nextGrip,true,true,true,0,consumed);
        referenceValid=saved;
    }
    if(which==4&&step==6&&GetTickCount64()>=due){
        if(LocalAlive()&&RoadControlled(Player())==Soldier()&&lastKit&&Value<void*>(lastKit,0x28)==Soldier())
            Log("ROADQA END gunnerExcluded=%d",rejectedGunner);
        else Log("ROADQA END lost infantry after exit");
        ++which;
    }
    if(which>=4||GetTickCount64()<due)return;
    due=GetTickCount64()+1000;
    void* player=Player();void* owner=Soldier();
    static unsigned polls=0;
    if(++polls%8==1)Log("ROADQA waiting mode=%d local=%p alive=%d owner=%p seat=%p",SniperOffline(),player,LocalAlive(),owner,RoadControlled(player));
    if(!SniperOffline()||!roadEnterNative||!player||!LocalAlive()||!owner)return;
    if(!started)started=GetTickCount64();
    if(GetTickCount64()-started<2000)return;
    if(driveTest&&step){
        if(step==3){if(RoadControlled(player)==owner){step=0;++which;if(which==2){Log("ROADQA END driving passed");which=4;}}return;}
        if(RoadControlled(player)!=target)return;
        const Vec position=Position(Value<Mat>(target,0x88));
        if(step==1){
            VehicleSample s{};
            if(!ReadVehicle(s)||!vehicleViewValid||!SameVehicle(s,vehicleSample))return;
            const float aligned=Dot(Row(Compose(vehicleBase,reference,Yaw(1.5707963f),1.f),2),Row(s.world,2));
            Log("ROADQA drive entry %s forwardDot=%.4f",drivers[which],aligned);
            if(aligned<.98f){Log("ROADQA END driver heading failed");which=4;return;}
            if(!stockView){
                VehicleCameras::View view{};
                if(!VehicleCameraView(view)){Log("ROADQA END missing wheel camera");which=4;return;}
                view.placement.enabled=true;view.placement.value[1]=.08f;view.placement.value[2]=-.20f;
                if(!PreviewVehicleCamera(view)){Log("ROADQA END driver preview failed");which=4;return;}
                if(!SaveVehicleCamera(view,false)){Log("ROADQA END edited driver save failed");which=4;return;}
            }
            driveStart=position;driveForward=Row(s.world,2);driveSince=GetTickCount64();wheelBaseline=oneHand=regripped=false;maximumSteer=0;step=2;due=driveSince+3200;return;
        }
        const Vec delta=Sub(position,driveStart);
        const Vec forward=Row(Value<Mat>(target,0x88),2);
        const float travel=Dot(delta,driveForward)*driveDirection;
        const float yaw=std::atan2(driveForward.z*forward.x-driveForward.x*forward.z,driveForward.x*forward.x+driveForward.z*forward.z)*57.29578f;
        Log("ROADQA actual turn %s yaw=%.2f degrees input=%.3f",drivers[which],yaw,maximumSteer);
        if(maximumSteer<.05f||std::abs(yaw)<.25f){Log("ROADQA END steering did not turn vehicle");which=4;return;}
        Log("ROADQA drive movement %s immersive=%d mode=%.0f input=%.0f travel=%.3f hands=%d/%d",drivers[which],int(Tuning().immersiveDriving),Tuning().drivingThrottle,driveDirection,travel,driving.control.hands[0].held,driving.control.hands[1].held);
        if(Tuning().immersiveDriving&&(!driving.control.hands[0].held||!driving.control.hands[1].held)){Log("ROADQA END wheel grip failed");which=4;return;}
        if(Tuning().immersiveDriving){
            if(!regripped){Log("ROADQA END independent wheel release/regrip failed");which=4;return;}
            Log("ROADQA wheel response %s maxSteer=%.3f cameraEdited=%d",drivers[which],maximumSteer,customPair);
            if(maximumSteer<.05f||customPair==stockView){Log("ROADQA END wheel turn or edited seating failed");which=4;return;}
        }
        if(customPair==stockView||travel<.3f){Log("ROADQA END camera or movement failed");which=4;return;}
        ClearDriving();roadQaExit=true;step=3;return;
    }
    if(cameraTest&&step){
        VehicleCameras::View active{};
        if(step==10){
            if(RoadControlled(player)!=owner)return;
            ++which;step=0;return;
        }
        if(!VehicleCameraView(active))return;
        auto& pose=active.placement;
        auto fail=[&](const char* reason){Log("ROADQA END camera failure: %s (%s)",reason,active.seat);which=4;step=0;};
        if(step==1){
            if(strcmp(active.model,cameraCases[which])||strcmp(active.seat,active.model))return;
            if(which==1){
                if(pose.enabled){fail("Humvee inherited the tank camera");return;}
                roadQaExit=true;step=10;return;
            }
            if(which==2||restart){
                if(!pose.enabled||pose.value[1]!=5.f||pose.value[2]!=-7.f){fail("lost saved driver profile");return;}
                if(cameraSection=="vehicle_camera_dzb2"){Log("ROADQA END DZB2 camera restored");which=4;return;}
                if(restart){
                    if(!SaveVehicleCamera(active,true)){fail("reset failed");return;}
                    step=9;return;
                }
                Log("ROADQA END camera profiles passed");which=4;return;
            }
            if(pose.enabled){fail("unexpected saved driver view");return;}
            if(cameraSection=="vehicle_camera_dzb2"){
                pose.enabled=true;pose.value[0]=.1f;pose.value[1]=.75f;
                if(!PreviewVehicleCamera(active)){fail("DZB2 live preview");return;}
                step=18;return;
            }
            pose.enabled=true;
            if(!PreviewVehicleCamera(active)){fail("cockpit preview");return;}
            step=11;return;
        }
        if(step==18){
            pose.value[1]=5.f;pose.value[2]=-7.f;
            if(!PreviewVehicleCamera(active)||!SaveVehicleCamera(active,false)){fail("DZB2 save");return;}
            step=19;return;
        }
        if(step==19){roadQaExit=true;step=10;return;}
        if(step==11){pose.value[1]=.05f;PreviewVehicleCamera(active);step=16;return;}
        if(step==16){cameraQaLean=2.5f;step=12;return;}
        if(step==12){cameraQaLean=0;step=13;return;}
        if(step==13){
            pose.value[1]=.75f;PreviewVehicleCamera(active);
            driveStart=Position(Value<Mat>(target,0x88));cameraQaDriveTank=true;step=17;due=GetTickCount64()+2400;return;
        }
        if(step==17){
            cameraQaDriveTank=false;
            const float metres=Length(Sub(Position(Value<Mat>(target,0x88)),driveStart));
            Log("CAMERAQA moving tank travel=%.3f",metres);
            if(metres<.2f){fail("tank did not move");return;}
            pose.enabled=true;pose.level=true;pose.value[0]=3.75f;pose.value[1]=5.f;pose.value[2]=-7.f;
            pose.value[3]=-26.f;pose.value[4]=-32.f;
            if(!PreviewVehicleCamera(active)){fail("live preview");return;}
            step=2;due=GetTickCount64()+2000;return;
        }
        if(step==2){
            if(!SaveVehicleCamera(active,false)){fail("save failed");return;}
            cockpitMode=active.mode;roadQaCameraKey=2;step=14;return;
        }
        if(step==14){
            if(active.mode==cockpitMode)return;
            if(pose.enabled){fail("camera mode inherited cockpit offsets");return;}
            Log("CAMERAQA independent modes cockpit=%d alternate=%d",cockpitMode,active.mode);
            roadQaCameraKey=1;step=15;return;
        }
        if(step==15){
            if(active.mode!=cockpitMode)return;
            if(!pose.enabled){fail("mode switch lost cockpit edit");return;}
            roadQaSeatKey=2;step=3;return;
        }
        if(step==3){
            if(!strcmp(active.seat,"ustnk_m1a2"))return;
            if(pose.enabled){fail("gunner inherited the driver profile");return;}
            roadQaSeatKey=1;step=4;return;
        }
        if(step==4){
            if(strcmp(active.seat,"ustnk_m1a2"))return;
            if(!pose.enabled||pose.value[1]!=5.f){fail("driver profile lost after F2");return;}
            roadQaExit=true;step=10;return;
        }
        if(step==9){
            if(pose.enabled||pose.value[1]!=0){fail("driver viewpoint still shifted");return;}
            Log("ROADQA END camera profiles passed after restart and reset");which=4;return;
        }
        return;
    }
    if(stockTransfers&&step){
        if(step==1){step=7;due=GetTickCount64()+34000;return;}
        if(step==7&&swap<8){roadQaSeatKey=positions[swap++];due=GetTickCount64()+700;return;}
        if(step==7){roadQaExit=true;step=4;due=GetTickCount64()+2000;return;}
        if(step==4){Log("ROADQA stock transferred and exited=%d",RoadControlled(player)==owner);step=8;due=GetTickCount64()+30000;return;}
        Log("ROADQA END stock transfers");which=4;return;
    }
    if(holdStock&&step){
        if(GetTickCount64()-started>=51000){
            Log("ROADQA END stock stayed=%d",RoadControlled(player)==target);
            which=4;
        }
        return;
    }
    if(GetEnvironmentVariableW(L"BF2VR_ROAD_QA_IDLE",nullptr,0)){
        if(GetTickCount64()-started>=45000){which=4;Log("ROADQA END idle");}
        return;
    }
    void* server=Value<void*>(game,0x59E348);
    if(!step){
        if(RoadControlled(player)!=owner)return;
        void* head=Value<void*>(ToyRegistry(),4);if(!head)return;
        unsigned budget=65536;target=nullptr;
        unsigned candidates=0;float nearest=1e9f;
        const Vec feet=Position(Value<Mat>(owner,0x88));
        void* manager=Class("PlayerManager");
        using ByIndex=void*(__thiscall*)(void*,int);
        const auto byIndex=Value<ByIndex>(Value<void*>(manager),8*4);
        if(reinterpret_cast<BYTE*>(byIndex)!=game+0xD8020)return;
        auto pick=[&](void* obj,unsigned){
            if(Value<void*>(obj)!=game+0x4F2430)return;
            char name[80]{};if(!VehicleName(Value<void*>(obj,0x14),name))return;
            if(!strcmp(name,"usjep_hmmwv_cupolabase")&&!rejectedGunner){
                rejectedGunner=!RoadProfile(obj);Log("ROADQA gunner excluded=%d seat=%s",rejectedGunner,name);
            }
            if(strcmp(name,driveTest?drivers[which]:cameraTest?cameraCases[which]:cases[which]))return;
            ++candidates;
            if(polls%8==1)Log("ROADQA candidate %s obj=%p profile=%d flags=%x driver=%p",name,obj,RoadProfile(obj),Value<unsigned>(obj,4),Value<void*>(obj,0x170));
            if(!VehicleObject(obj)||Value<void*>(Value<void*>(obj,0x170),4))return;
            void* hull=RoadQaHull(obj);
            const Vec location=Position(Value<Mat>(hull,0x88));
            const float meters=Length(Sub(location,feet));
            if(!std::isfinite(meters)||meters>=nearest||Length(location)<1.f)return;
            for(int id=0;id<256;++id){
                void* bot=byIndex(manager,id);void* botSeat=RoadControlled(bot);
                if(bot&&bot!=player&&Value<void*>(botSeat)==game+0x4F2430&&RoadQaHull(botSeat)==hull)return;
            }
            target=obj;nearest=meters;
        };
        auto visit=[&](void* obj,unsigned id){
            if(Value<void*>(obj)!=game+0x4F2430||!VehicleObject(obj)||Value<void*>(obj,0x28))return;
            pick(obj,id);
            void* todo[256]={Value<void*>(obj,0x30)};
            unsigned size=1;
            for(unsigned n=0;size&&n<512;++n){
                void* part=todo[--size];if(!part)continue;pick(part,id);
                if(size>253)break;
                todo[size++]=Value<void*>(part,0x2c);todo[size++]=Value<void*>(part,0x30);
            }
        };
        VisitToyBranch(Value<void*>(head,4),head,0,budget,visit);
        if(!target){if(polls%8==1)Log("ROADQA looking for %s total=%u",cameraTest?cameraCases[which]:cases[which],candidates);return;}
        if(Value<void*>(Value<void*>(target,0x170),4))return;
        before=Value<unsigned>(target,0x180);
        originalCamera=RoadSeatCamera(target);
        Log("ROADQA try %s profile=%d ownCameras=%u seat=%p mount=%p distance=%.2fm",cameraTest?cameraCases[which]:cases[which],RoadProfile(target),before,target,Value<void*>(target,0x250),nearest);
        void* root=target;
        for(unsigned n=0;n<32&&Value<void*>(root,0x28);++n)root=Value<void*>(root,0x28);
        Log("ROADQA object=%d flags=%x wheel=%d slots=%p..%p occupant=%p",VehicleObject(target),Value<unsigned>(target,4),RoadWheel(root,"usjep_hmmwv_steeringwheel"),Value<void*>(target,0x1c0),Value<void*>(target,0x1c4),Value<void*>(target,0x170));
        if(!cameraTest&&!RoadProfile(target)){Log("ROADQA END profile rejected");which=4;return;}
        if(holdStock||driveTest&&GetEnvironmentVariableW(L"BF2VR_STOCK_DRIVER_QA",nullptr,0))roadEnterNative(server,player,target,false);
        else RoadQaEnter(server,player,target);
        step=1;return;
    }
    if(step==1){
        const bool entered=RoadControlled(player)==target&&Value<void*>(owner,0x28)==target;
        const bool personal=entered&&roadActiveSeat.load()==target&&Value<unsigned>(target,0x180)==before;
        if(which==0){
            Log("ROADQA driver camera original=%d",originalCamera&&RoadSeatCamera(target)==originalCamera);
            Mat cockpit;
            if(Read(originalCamera,0x88,cockpit)&&VehicleFrame(cockpit)){
                Mat previous=cockpit;
                SetPosition(previous,Add(Position(cockpit),{0,1,0}));
                UpdateVehicleView(previous);
                const float offset=Length(Sub(Position(vehicleBase),Position(cockpit)));
                Log("ROADQA driver matched eye=%d offset=%.5fm",vehicleViewValid&&offset<.005f,offset);
            }
        }
        Log("ROADQA occupied %s entered=%d personal=%d empty=%d nativeItem=%d",cases[which],entered,personal,InventoryStowed(owner),Value<int>(owner,0x1E0));
        if(personal){
            Runtime::Frame f{};f.head=Identity();f.focused=f.valid=true;f.origin=1;
            f.hands[1].gripValid=true;f.hands[1].grip=Identity();f.tick=GetTickCount64();
            const auto cfg=Tuning();const int item=Value<int>(owner,0x1E0);
            const int slot=item==2?3:2;
            Vec hip=SlotPoint(slot,cfg.slotHeight,cfg.slotOffsets,cfg.pistolChest);
            if(slot==3&&cfg.pistolChest)hip=Add(InventoryGameplay::SlotBase(3,cfg.slotHeight,true),
                {cfg.pistolChestOffset[0],cfg.pistolChestOffset[1],cfg.pistolChestOffset[2]});
            bool consume=false;const bool saved=referenceValid;referenceValid=true;
            SetPosition(f.hands[1].grip,hip);
            auto grip=[&](bool down){f.tick+=10;return UpdateBodySlots(f,true,true,down,0,consume);};
            grip(true);const bool heldEntry=InventoryStowed(owner);
            grip(false);SetPosition(f.hands[1].grip,{0,.2f,1.f});grip(true);
            const bool away=InventoryStowed(owner);grip(false);
            SetPosition(f.hands[1].grip,hip);const int selection=grip(true);
            Log("ROADQA grip %s heldEntryEmpty=%d awayEmpty=%d hipResult=%d equipped=%d emptyAfter=%d",
                cases[which],heldEntry,away,selection,item,InventoryStowed(owner));
            referenceValid=saved;
            roadQaWeapon=InventoryItem(owner,item);roadQaRounds=-1;
            step=2;return;
        }
        Log("ROADQA END native soldier unavailable");which=4;return;
    }
    if(step==2){startingRounds=roadQaRounds;step=3;return;}
    if(step==3){
        Log("ROADQA ammo %s before=%d after=%d",cases[which],startingRounds,roadQaRounds);
        RoadWeaponTrigger(true,false);roadQaWeapon=nullptr;
        const auto tune=Tuning();alternateItem=Value<int>(owner,0x1E0)==3?2:3;
        const int slot=alternateItem==2?3:2;
        nextGrip={};nextGrip.valid=nextGrip.focused=true;nextGrip.origin=1;nextGrip.head=Identity();
        nextGrip.hands[1].gripValid=true;nextGrip.hands[1].grip=Identity();
        Vec point=SlotPoint(slot,tune.slotHeight,tune.slotOffsets,tune.pistolChest);
        if(slot==3&&tune.pistolChest)point=Add(InventoryGameplay::SlotBase(3,tune.slotHeight,true),
            {tune.pistolChestOffset[0],tune.pistolChestOffset[1],tune.pistolChestOffset[2]});
        roadQaSimulatingGrip.store(true);
        SetPosition(nextGrip.hands[1].grip,point);bool consume=false;const bool saved=referenceValid;referenceValid=true;
        nextGrip.tick=GetTickCount64();UpdateBodySlots(nextGrip,true,true,false,0,consume);
        int request=UpdateBodySlots(nextGrip,true,true,true,0,consume);
        referenceValid=saved;if(request==alternateItem)roadQaSelect=request;
        Log("ROADQA request %s alternate=%d draw=%d",cases[which],alternateItem,request);
        step=5;
        due=GetTickCount64()+(which==0&&!rounds?32000:which==3?12000:1800);return;
    }
    if(step==5){
        Log("ROADQA switch %s requested=%d equipped=%d empty=%d sameSeat=%d pending=%d grip=%d parent=%p owner=%p",
            cases[which],alternateItem,Value<int>(owner,0x1E0),InventoryStowed(owner),RoadControlled(player)==target,
            inventoryHands.pending,bodySlots.pressed,Value<void*>(InventoryItem(owner,alternateItem),0x28),owner);
        bool consumed=false;const bool saved=referenceValid;referenceValid=true;
        nextGrip.tick=GetTickCount64();UpdateBodySlots(nextGrip,true,true,false,0,consumed);
        if(!InventoryStowed(owner))UpdateBodySlots(nextGrip,true,true,true,0,consumed);
        referenceValid=saved;
        Log("ROADQA holster %s empty=%d",cases[which],InventoryStowed(owner));
        roadQaSimulatingGrip.store(false);RoadWeaponTrigger(true,false);
        if(which==0){
            referenceValid=true;
            nextGrip.tick=GetTickCount64();
            UpdateBodySlots(nextGrip,true,true,false,0,consumed);
            UpdateBodySlots(nextGrip,true,true,true,0,consumed);
            referenceValid=saved;
            Log("ROADQA wheel drawn before F2=%d",!InventoryStowed(owner));
            roadQaSeatKey=positions[0];step=7;due=GetTickCount64()+700;return;
        }
        roadQaExit=true;
        step=4;return;
    }
    if(step==7){
        void* seat=RoadControlled(player);
        char name[80]{};VehicleTemplateName(Value<void*>(seat,0x14),name);
        const int key=positions[swap];
        const bool sameHull=seat&&RoadQaHull(seat)==target;
        const char* names[]={"usjep_hmmwv","usjep_hmmwv_cupolabase",
            "usjep_hmmwv_codriver","usjep_hmmwv_rear_passenger"};
        const bool destination=sameHull&&!strcmp(name,names[key-1])&&
            (key==2?!CurrentRoadSeat(owner):CurrentRoadSeat(owner)==seat&&InventoryStowed(owner));
        const bool driverCam=originalCamera&&RoadSeatCamera(target)==originalCamera;
        Log("ROADQA wheel F%d seat=%s destination=%d driverCamera=%d",key,name,destination,driverCam);
        if(!destination||!driverCam){Log("ROADQA END seat transfer failed");which=4;return;}
        if(++swap<sizeof(positions)/sizeof(positions[0]))roadQaSeatKey=positions[swap];
        else {roadQaExit=true;step=4;}
        due=GetTickCount64()+700;return;
    }
    Log("ROADQA exit %s infantry=%d restored=%d",cases[which],RoadControlled(player)==owner,Value<unsigned>(target,0x180)==before);
    if(which==0&&repeated&&++rounds<5){
        swap=0;step=0;return;
    }
    ++which;step=0;
    if(which==4){step=6;due=GetTickCount64()+28000;}
}
