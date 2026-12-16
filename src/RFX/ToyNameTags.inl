// BF2 projects a tag for a specific player before uploading its two quads.
// Both operations retain Battlefield's own visibility, color, and distance.
using ToyTagProjectFn=void*(__thiscall*)(void*,void*,Vec,void*);
using ToyTagUploadFn=void(__thiscall*)(void*);
ToyTagProjectFn toyTagProject=nullptr;
ToyTagUploadFn toyTagUpload=nullptr;
struct ToyTagSizes {
    void* renderer=nullptr;
    float desired[64]{},uploaded[64]{};
    void* tags[64]{};
    float screen[64][2]{};
    void Reset(void* next){
        renderer=next;std::fill_n(tags,64,nullptr);
        std::fill_n(desired,64,1.f);std::fill_n(uploaded,64,1.f);
    }
} toyTagSizes;
void* __fastcall ToyTagProject(void* manager,void*,void* result,Vec position,void* tag){
    int screenSlot=-1;
    if(Value<int>(tag,0x0C)==0){
        void* renderer=Value<void*>(manager,0x344);
        const int slot=Value<int>(tag,8);
        if(renderer&&slot>=0&&slot<64){
            if(renderer!=toyTagSizes.renderer)toyTagSizes.Reset(renderer);
            screenSlot=slot;toyTagSizes.tags[slot]=tag;
            void* player=Value<void*>(Value<void*>(tag,0xC0),4);
            void* soldier=Value<void*>(Value<void*>(player,0xCC),4);
            void* mesh=Value<void*>(soldier,0x38);
            ToySoldiers::Frame frame{};int group=-1;
            const auto owner=toyOwners.find(mesh);
            if(owner!=toyOwners.end()&&owner->second.object==soldier&&ToyMeshFrame(mesh,frame,group)){
                position=Add(frame.feet,Scale(Sub(position,frame.feet),frame.size));
                toyTagSizes.desired[slot]=frame.size;
            }else toyTagSizes.desired[slot]=1;
        }
    }
    void* projected=toyTagProject(manager,result,position,tag);
    if(screenSlot>=0&&projected)memcpy(toyTagSizes.screen[screenSlot],projected,sizeof(toyTagSizes.screen[screenSlot]));
    return projected;
}
void __fastcall ToyTagUpload(void* renderer,void*){
    const int count=Value<int>(renderer,0x384C);
    if(renderer!=toyTagSizes.renderer||count<1||count>64||Value<int>(renderer,0x3854)!=0){
        toyTagUpload(renderer);return;
    }
    if(toyOwners.empty())std::fill_n(toyTagSizes.desired,64,1.f);
    if(!std::equal(toyTagSizes.desired,toyTagSizes.desired+count,toyTagSizes.uploaded)){
        const BYTE dirty=1;
        Copy(static_cast<BYTE*>(renderer)+0x3848,&dirty,1);
    }
    if(!Value<BYTE>(renderer,0x3848)){toyTagUpload(renderer);return;}
    struct TagVertex {float x,y,z,u,v;short index[4];};
    static_assert(sizeof(TagVertex)==28,"Retail BF2 Nametag.fx declaration");
    auto* vertices=reinterpret_cast<TagVertex*>(static_cast<BYTE*>(renderer)+0x48);
    float saved[512][2];
    for(int i=0;i<count*8;++i){
        auto& v=vertices[i];const int slot=v.index[0];
        saved[i][0]=v.x;saved[i][1]=v.y;
        if(slot>=0&&slot<count){v.x*=toyTagSizes.desired[slot];v.y*=toyTagSizes.desired[slot];}
    }
    __try{toyTagUpload(renderer);}
    __finally{
        for(int i=0;i<count*8;++i){vertices[i].x=saved[i][0];vertices[i].y=saved[i][1];}
    }
    std::copy_n(toyTagSizes.desired,count,toyTagSizes.uploaded);
}
// Squad badges and status icons use a second shader. Its anchor has a fixed
// screen-space margin, while its 2x2 rotation controls the size of the sprite.
void ScaleToyTagIcon(void* tag,float* uniform,bool rotation){
    const int slot=Value<int>(tag,8);
    if(!tag||slot<0||slot>=64||toyTagSizes.tags[slot]!=tag||Value<int>(tag,0x0C)!=0||toyOwners.empty())return;
    const float size=toyTagSizes.desired[slot];
    if(size==1.f)return;
    if(rotation){
        for(int i=0;i<4;++i)uniform[i]*=size;
    }else{
        for(int i=0;i<2;++i){
            const float anchor=toyTagSizes.screen[slot][i];
            uniform[i]=anchor+(uniform[i]-anchor)*size;
        }
    }
}
enum class ToyIconUniform { Position, Rotation };
struct ToyIconSite { size_t call; int vectorOffset; bool squad; ToyIconUniform uniform; };
constexpr ToyIconSite toyIconSites[]={
    {0x1B236D,-0x38,false,ToyIconUniform::Position},
    {0x1B255B,-0x68,false,ToyIconUniform::Rotation},
    {0x1B4055,-0x74,true,ToyIconUniform::Position},
    {0x1B40C9,-0xC8,true,ToyIconUniform::Rotation},
};
void* toyFindIconUniform=nullptr;
void __cdecl PrepareToyIcon(const BYTE* after,void* current,BYTE* frame){
    for(const auto& site:toyIconSites)if(after==render+site.call+5){
        void* tag=site.squad?Value<void*>(frame-0x14):current;
        ScaleToyTagIcon(tag,reinterpret_cast<float*>(frame+site.vectorOffset),site.uniform==ToyIconUniform::Rotation);
        return;
    }
}
// The original effect lookup receives the same ECX and stack argument. EBP
// still describes the native draw's local uniform and ESI its current tag.
__declspec(naked) void ToyIconLookup(){
    __asm {
        push ecx
        push ebp
        push esi
        push dword ptr [esp+12]
        call PrepareToyIcon
        add esp,12
        pop ecx
        jmp dword ptr [toyFindIconUniform]
    }
}
bool InstallToyTags(){
    const BYTE project[]={0x55,0x8B,0xEC,0x83,0xEC,0x28};
    const BYTE upload[]={0x53,0x8B,0xD9,0x80,0xBB,0x48,0x38,0,0,0};
    const BYTE worldInput[]={0x8B,0x7D,0x18,0xD9,0x5D,0x0C};
    const BYTE quads[]={0x8D,0x73,0x48,0xF3,0xA5};
    if(!Match(render+0x12D2C9,worldInput,sizeof(worldInput))||
       !Match(render+0x1B0B39,quads,sizeof(quads))||!Match(render+0x1B0B00,upload,sizeof(upload)))return false;
    for(const auto& site:toyIconSites){
        const BYTE* call=render+site.call;
        if(call[0]!=0xE8||call+5+Value<LONG>(call,1)!=render+0x1E550)return false;
    }
    toyFindIconUniform=render+0x1E550;
    for(const auto& site:toyIconSites)if(!RedirectRelativeCall(render+site.call,reinterpret_cast<void*>(&ToyIconLookup)))return false;
    return Jump(render+0x12D1F0,project,sizeof(project),reinterpret_cast<void*>(&ToyTagProject),reinterpret_cast<void**>(&toyTagProject))&&
           Jump(render+0x1B0B00,upload,sizeof(upload),reinterpret_cast<void*>(&ToyTagUpload),reinterpret_cast<void**>(&toyTagUpload));
}
