// BF2+31DB50 lazily rebuilds +88 from *+CC and parent+28. Directly reading
// +88 can therefore be a frame late. Compose the same verified local chain
// against the hull sample used by the camera; never write native objects.
bool vehicleAttachmentProfile=false;
bool InstallVehicleAttachment(){
    const BYTE layout[]={0x56,0x8B,0xF1,0x8B,0x46,4,0x25,0,0x80,8,0,0x3D,0,0,8,0,0x75,0x1E,
        0x8B,0x4E,0x28,0x8B,0x11,0xFF,0x92,0x80,0,0,0,0x50,0x8B,0x86,0xCC,0,0,0,0x50,0x8D,0x8E,0x88,0,0,0};
    return Match(game+0x31DB50,layout,sizeof(layout));
}
bool VehicleAttachmentLocal(void* object,const VehicleSample& s,Mat& local){
    if(!vehicleAttachmentProfile)return false;
    local=Identity();void* seen[24]{};unsigned count=0;
    while(object&&object!=s.root&&count<24){
        for(unsigned i=0;i<count;++i)if(seen[i]==object)return false;
        seen[count++]=object;
        if(!VehicleObject(object))return false;
        void* parent=Value<void*>(object,0x28);Mat relative{};
        if(!parent||parent==object||!Read(Value<void*>(object,0xCC),0,relative)||!Rigid(relative))return false;
        local=Mul(local,relative);object=parent;
    }
    return object==s.root&&Rigid(s.world);
}
bool NativeAttachmentWorld(void* object,const VehicleSample& s,Mat& world){
    Mat local;
    if(!VehicleAttachmentLocal(object,s,local))return false;
    SetPosition(local,Scale(Position(local),s.rootScale));
    world=Mul(local,s.world);return Rigid(world);
}
bool AttachedVehicleWorld(void* object,const VehicleSample& s,Mat& world){
    Mat local;
    if(!VehicleAttachmentLocal(object,s,local))return false;
    SetPosition(local,Scale(Position(local),s.rootScale*s.drawRatio));
    const auto hull=ToyHullFrame(s.root,s.world,s.toyGroup,s.bakedSize,s.drawRatio);
    world=Mul(local,hull.Camera(s.world));return Rigid(world);
}
