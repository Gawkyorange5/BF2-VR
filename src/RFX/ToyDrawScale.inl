// A queued BF2 draw can read its instance again after Prepare returns.
// Keep our matrix storage and bindings alive through the complete scene.
struct ToyDrawPose {
    Mat skin{};
    std::vector<Mat> parts;
    std::vector<const Mat*> pointers;
    void* mesh=nullptr;
    void* original=nullptr;
    void* replacement=nullptr;
    unsigned field=0;
    ULONGLONG lastUse=0;
};
std::map<void*,ToyDrawPose> toyDraws;
std::vector<ToyDrawPose*> toyBound;
bool toyDrawing=false;

void ToyPoseDirty(void* mesh,bool skin){
    const DWORD stale=0xffffffff;
    Copy(static_cast<BYTE*>(mesh)+0x20,&stale,4);
    if(skin){
        Copy(static_cast<BYTE*>(mesh)+0x34C,&stale,4);
        Copy(static_cast<BYTE*>(mesh)+0x350,&stale,4);
    }
}
void PreserveToyAnimation(ToyDrawPose& draw){
    if(draw.field!=0x25C)return;
    const auto first=reinterpret_cast<uintptr_t>(draw.parts.data());
    const auto end=first+draw.parts.size()*sizeof(Mat);
    for(size_t i=0;i<draw.pointers.size();++i){
        const auto ptr=reinterpret_cast<uintptr_t>(draw.pointers[i]);
        if(ptr&&(ptr<first||ptr>=end))
            Copy(static_cast<BYTE*>(draw.original)+i*sizeof(void*),&draw.pointers[i],sizeof(void*));
    }
}
void RestoreToyDraws(){
    for(auto* draw:toyBound){
        if(draw->replacement&&Value<void*>(draw->mesh,draw->field)==draw->replacement){
            PreserveToyAnimation(*draw);
            Copy(static_cast<BYTE*>(draw->mesh)+draw->field,&draw->original,sizeof(void*));
            ToyPoseDirty(draw->mesh,draw->field==0x5C);
        }
        draw->replacement=nullptr;
    }
    toyBound.clear();toyDrawing=false;
}
void BindToyDraw(void* mesh,bool skin);
const std::vector<Mat>* OccupiedDrawPalette(void* mesh);
void BeginToyDraws(){
    RefreshToyVehicles();
    static ULONGLONG nextSweep=0;
    const auto now=GetTickCount64();
    if(now>=nextSweep){
        nextSweep=now+3000;
        for(auto it=toyDraws.begin();it!=toyDraws.end();){
            if(now-it->second.lastUse>3000)it=toyDraws.erase(it);
            else ++it;
        }
    }
    toyDrawing=!toyOwners.empty();

}
void BindToyDraw(void* mesh,bool skin){
    const auto* occupied=skin?nullptr:OccupiedDrawPalette(mesh);
    if(!toyDrawing&&!occupied)return;
    ToySoldiers::Frame frame{};int group=-1;
    if(!occupied&&!ToyMeshFrame(mesh,frame,group))return;
    auto& draw=toyDraws[mesh];
    const bool alreadyBound=draw.replacement!=nullptr;
    if(alreadyBound&&Value<void*>(mesh,draw.field)==draw.replacement){
        // BF2 animates rotors and third-person weapons between visibility
        // collection and Prepare. Its setters can refresh the part pointers.
        // Forward those writes to BF2's own table, then derive a fresh palette
        // from the current native pose immediately before queuing this draw.
        if(skin)return;
        PreserveToyAnimation(draw);
        Copy(static_cast<BYTE*>(mesh)+draw.field,&draw.original,sizeof(void*));
    }
    draw.replacement=nullptr;
    draw.mesh=mesh;draw.field=skin?0x5C:0x25C;
    draw.original=Value<void*>(mesh,draw.field);
    if(!draw.original)return;
    void* replacement=nullptr;
    if(skin){
        Mat native{};
        if(!Read(draw.original,0,native)||!Rigid(native))return;
        draw.skin=frame.Mesh(native);
        replacement=&draw.skin;
    }else if(occupied){
        draw.parts=*occupied;
        draw.pointers.resize(draw.parts.size());
        for(size_t i=0;i<draw.parts.size();++i)draw.pointers[i]=&draw.parts[i];
        replacement=draw.pointers.data();
    }else{
        const int count=Value<int>(Value<void*>(mesh,0x258),0x120);
        if(count<1||count>512)return;
        draw.parts.resize(count);draw.pointers.resize(count);
        for(int i=0;i<count;++i){
            const Mat* native=nullptr;
            if(!Read(draw.original,i*sizeof(void*),native))return;
            draw.pointers[i]=nullptr;
            if(!native){if(i==0)return;continue;}
            // The native Prepare method treats this shared identity pointer
            // as "use root for all remaining nodes", including weapon parts.
            if(i==1&&native==reinterpret_cast<const Mat*>(render+0x247B60)){
                std::fill(draw.pointers.begin()+1,draw.pointers.end(),draw.pointers[0]);break;
            }
            Mat part{};
            if(!Read(native,0,part))return;
            // Some animated parts carry non-unit scale or collapse to zero.
            // Preserve that articulation as we scale the whole assembly.
            if(!std::isfinite(part.m[3][0]+part.m[3][1]+part.m[3][2])||std::abs(part.m[3][3]-1.f)>.01f){
                // Unused native part slots may hold a zero matrix.
                if(i==0)return;
                draw.parts[i]=part;
            }else draw.parts[i]=frame.Mesh(part);
            draw.pointers[i]=&draw.parts[i];
        }
        replacement=draw.pointers.data();
    }
    // All allocations finish before installing a pointer into the instance.
    if(!alreadyBound)toyBound.push_back(&draw);
    if(!Copy(static_cast<BYTE*>(mesh)+draw.field,&replacement,sizeof(void*))){if(!alreadyBound)toyBound.pop_back();return;}
    draw.replacement=replacement;draw.lastUse=GetTickCount64();
    ToyPoseDirty(mesh,skin);
    if(occupied)return;
    static float reported[5][2]{};
    auto& last=reported[group+1][skin?1:0];
    if(std::abs(last-frame.size)>.0001f){
        Log("TOY5 submitted group=%d kind=%s ratio=%.3f parts=%u",group,skin?"soldier":"bundle",frame.size,skin?1u:(unsigned)draw.parts.size());
        last=frame.size;
    }
}
