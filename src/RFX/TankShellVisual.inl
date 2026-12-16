// BF2 creates a separate GenericProjectile for its tracer. The owning shell's
// +210 weak reference points to that object's +154 projectile interface, not
// to its Object base. MeshParticleMesh draws a palette of up to 26 matrices
// and a per-instance float4 size at +5C. See the r178 native ABI audit.
// Only this local followed shot is adjusted, only inside its draw call.
struct ShellVisual {
    void* projectile=nullptr;void* tracerInterface=nullptr;void* mesh=nullptr;void* definition=nullptr;
    unsigned count=0;Mat matrices[26]{};Mat* palette[26]{};float size[4]{};
} shellVisual;
bool shellVisualProfile=false;
using ShellMeshDraw=void(__thiscall*)(void*,unsigned,bool);
ShellMeshDraw originalShellMeshDraw=nullptr;
void* ShellTracer(void* projectile){
    if(!projectile||Value<void*>(projectile,0x154)!=game+0x4F8788)return nullptr;
    void* p=Value<void*>(Value<void*>(projectile,0x210),4);
    return Value<void*>(p)==game+0x4F8788?p:nullptr;
}
Vec CaptureShellVisual(void* projectile,Vec physical,float speed){
    shellVisual={};
    if(!shellVisualProfile)return physical;
    void* iface=ShellTracer(projectile);
    void* object=iface?static_cast<BYTE*>(iface)-0x154:nullptr;
    void* mesh=Value<void*>(object,0x38);
    const auto fail=[&](){
        if(!shellFlight.visualReported){shellFlight.visualReported=true;Log("SHELL178 visual fallback tracer=%p mesh=%p table=%p",iface,mesh,Value<void*>(mesh));}
        return physical;
    };
    if(!object||!VehicleObject(object)||!Value<void*>(object,0x14)||
       (!shellFlight.context.infantry&&Value<void*>(object,0x14)!=shellFlight.definition)||Value<void*>(mesh)!=render+0x221B90)return fail();
    const unsigned count=Value<unsigned>(Value<void*>(mesh,0x44));
    void* palette=Value<void*>(mesh,0x38);float size[4]{};
    if(!count||count>26||!palette||!Copy(size,static_cast<BYTE*>(mesh)+0x5C,sizeof(size)))return fail();
    for(float f:size)if(!std::isfinite(f)||f<0||f>10000)return fail();
    if(size[0]<=0||size[1]<=0||size[2]<=0)return fail();
    for(unsigned i=0;i<count;++i){
        if(!Read(Value<void*>(palette,i*4),0,shellVisual.matrices[i])||!Rigid(shellVisual.matrices[i])){shellVisual={};return fail();}
        shellVisual.palette[i]=&shellVisual.matrices[i];
    }
    const Vec displayed=Position(shellVisual.matrices[0]);
    // Never attach to a distant/stale/reused native visual. Fall back to the
    // verified physical sample without modifying that object's rendering.
    if(Length(Sub(displayed,physical))>5.f+speed*.10f){shellVisual={};return fail();}
    shellVisual.projectile=projectile;shellVisual.tracerInterface=iface;shellVisual.mesh=mesh;shellVisual.count=count;
    shellVisual.definition=Value<void*>(object,0x14);
    memcpy(shellVisual.size,size,sizeof(size));
    // Native tank tracers can stretch to twelve times their base length;
    // a camera two metres behind then sits inside the glowing ribbon. Keep
    // its native width/colour and cap only length for this close-up view.
    shellVisual.size[2]=std::min(size[2],std::max(size[0],size[1]));
    if(!shellFlight.visualReported){shellFlight.visualReported=true;Log("SHELL178 visual locked per stereo pair mesh=%p parts=%u physicsGap=%.3f length=%.3f->%.3f",mesh,count,Length(Sub(displayed,physical)),size[2],shellVisual.size[2]);}
    return displayed;
}
void __fastcall ShellMeshDrawHook(void* self,void*,unsigned mode,bool transparent){
    const auto& v=shellVisual;
    const bool target=shellPairActive&&eyeActive&&activeEye>=0&&activeEye<2&&
        GetCurrentThreadId()==shellThread&&self==v.mesh&&v.count&&
        Value<void*>(shellFlight.weak,4)==v.projectile&&Value<void*>(v.projectile,0x7C)==shellFlight.weak&&
        Value<void*>(v.projectile,0x14)==shellFlight.definition&&ShellTracer(v.projectile)==v.tracerInterface&&
        Value<void*>(static_cast<BYTE*>(v.tracerInterface)-0x154,0x14)==v.definition&&
        Value<void*>(static_cast<BYTE*>(v.tracerInterface)-0x154,0x38)==self&&Value<void*>(self)==render+0x221B90;
    if(!target){originalShellMeshDraw(self,mode,transparent);return;}
    void* palette=Value<void*>(self,0x38);float size[4]{};
    if(!palette||!Copy(size,static_cast<BYTE*>(self)+0x5C,sizeof(size))){originalShellMeshDraw(self,mode,transparent);return;}
    void* replacement=static_cast<void*>(shellVisual.palette);
    // Redirect palette pointers to our private snapshot. Never write through
    // a native matrix pointer: it can alias the physics object's transform.
    __try{
        if(!Copy(static_cast<BYTE*>(self)+0x38,&replacement,sizeof(replacement))||
           !Copy(static_cast<BYTE*>(self)+0x5C,v.size,sizeof(v.size))){
            Copy(static_cast<BYTE*>(self)+0x38,&palette,sizeof(palette));
            Copy(static_cast<BYTE*>(self)+0x5C,size,sizeof(size));
        }
        originalShellMeshDraw(self,mode,transparent);
    }__finally{
        Copy(static_cast<BYTE*>(self)+0x38,&palette,sizeof(palette));
        Copy(static_cast<BYTE*>(self)+0x5C,size,sizeof(size));
    }
}
bool InstallShellVisual(){
    const BYTE draw[]={0x55,0x8B,0xEC,0x81,0xEC,0x8C,1,0,0};
    const BYTE link[]={0x55,0x8B,0xEC,0x56,0x57,0x8D,0x45,8};
    const BYTE palette[]={0x8B,0x41,0x38,0x8B,0,0xC3};
    shellVisualProfile=Match(game+0x2147E0,link,sizeof(link))&&Value<void*>(game,0x4F8788+0xD8)==game+0x2147E0&&
        Match(render+0x1B0110,palette,sizeof(palette))&&Value<void*>(render,0x221B90+0x48)==render+0x1B0110&&
        Jump(render+0x1B02A0,draw,sizeof(draw),reinterpret_cast<void*>(&ShellMeshDrawHook),reinterpret_cast<void**>(&originalShellMeshDraw));
    return shellVisualProfile;
}
