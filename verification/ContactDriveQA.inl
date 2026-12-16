// Built only in the isolated Dragon Valley test client. The Python scenario
// positions the actors once, then normal BF2 input and physics move them.
int qaFootInput=0,qaTankDrive=-1;
void ToyDriveTestTick(){
    static ULONGLONG poll=0;
    const auto now=GetTickCount64();
    if(now>=poll){
        poll=now+50;
        FILE* stream=nullptr;
        qaFootInput=0;qaTankDrive=-1;
        if(!fopen_s(&stream,"toy-contact-drive.txt","r")){
            int foot=0,drive=-1;
            if(fscanf_s(stream,"%d %d",&foot,&drive)==2){qaFootInput=foot;qaTankDrive=drive;}
            fclose(stream);
        }
    }
    if(qaTankDrive<0)return;
    for(const auto& item:toyOwners){
        const auto& owner=item.second;
        if(owner.group!=0||owner.root!=owner.object||Value<void*>(owner.root,0x14)!=owner.definition)continue;
        char name[80]{};
        if(!VehicleName(owner.definition,name)||strcmp(name,"ustnk_m1a2"))continue;
        Vec p=Value<Vec>(owner.root,0xB8);
        if(std::abs(p.x+324.f)>9.f||std::abs(p.z+258.f)>17.f)continue;
        void* physics=nullptr;void* setter=nullptr;Vec velocity{};
        if(WingPhysics(owner.root,physics,setter,velocity)){
            velocity.x=std::max(-4.f,std::min(4.f,(-324.f-p.x)*6.f));velocity.z=(float)qaTankDrive;
            WingSetVelocity(physics,setter,velocity);
        }
    }
}
bool ToyDriveTestSoldier(void* soldier,void* context,const void* input,float seconds,unsigned flags){
    if(!qaFootInput||soldier!=Soldier()||!input)return false;
    struct Packet {float axis[64];unsigned mask[6];} packet{};
    if(!Copy(&packet,input,sizeof(packet)))return false;
    packet.mask[0]|=9;
    const float yaw=(Value<float>(soldier,0x224)+Value<float>(soldier,0x240))*.01745329252f;
    const float right=std::sin(yaw),forward=-std::cos(yaw);
    packet.axis[0]=std::copysign(std::sqrt(std::abs(right)),right);
    packet.axis[3]=std::copysign(std::sqrt(std::abs(forward)),forward);
    originalInfantryUpdate(soldier,context,&packet,seconds,flags);
    return true;
}
