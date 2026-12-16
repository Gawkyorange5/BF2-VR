// BF2 submits the dynamic shadow map separately from the visible scene.
// Its two draw routines use the same instance palettes as the color pass.
using ToyShadowFn=uintptr_t(__thiscall*)(void*,uintptr_t,uintptr_t,uintptr_t,uintptr_t,uintptr_t,uintptr_t);
ToyShadowFn toyBundleShadow=nullptr,toySkinShadow=nullptr;
template<bool skin>
uintptr_t __fastcall ToyShadow(void* mesh,void*,uintptr_t a,uintptr_t b,uintptr_t c,uintptr_t d,uintptr_t e,uintptr_t f){
    const ToyShadowFn original=skin?toySkinShadow:toyBundleShadow;
    if(!toyOwners.count(mesh))return original(mesh,a,b,c,d,e,f);
    const bool independent=!toyDrawing;
    if(independent)toyDrawing=true;
    uintptr_t result;
    __try{
        BindToyDraw(mesh,skin);
        result=original(mesh,a,b,c,d,e,f);
    }__finally{
        if(independent)RestoreToyDraws();
    }
    return result;
}
bool InstallToyShadows(){
    const BYTE bundle[]={0x55,0x8B,0xEC,0x83,0xEC,0x70};
    const BYTE skin[]={0x55,0x8B,0xEC,0x81,0xEC,0xAC,0,0,0};
    if(Value<void*>(render,0x21B350+8*4)!=render+0x106C00||
       Value<void*>(render,0x221410+8*4)!=render+0x1A8B90||
       !Match(render+0x106C00,bundle,sizeof(bundle))||!Match(render+0x1A8B90,skin,sizeof(skin)))return false;
    return Jump(render+0x106C00,bundle,sizeof(bundle),reinterpret_cast<void*>(&ToyShadow<false>),reinterpret_cast<void**>(&toyBundleShadow))&&
           Jump(render+0x1A8B90,skin,sizeof(skin),reinterpret_cast<void*>(&ToyShadow<true>),reinterpret_cast<void**>(&toySkinShadow));
}
