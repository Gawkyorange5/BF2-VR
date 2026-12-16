// Prepared before scope eye-relief tests: touching the scope works while
// holding the rifle below your face. Coordinates are tracking metres.
struct ScopeZoomContact {
    void* owner=nullptr;void* weapon=nullptr;Vec rear{},front{};
    std::uint64_t origin=0,frame=0;ULONGLONG tick=0;
} scopeZoomContact;
ScopeZoom::Input scopeZoomInput;
bool UpdateSniperScopeZoom(const Runtime::Frame& f,bool enabled){
    const auto now=GetTickCount64();const auto& hand=f.hands[0];const auto& contact=scopeZoomContact;
    const bool tracked=f.valid&&f.focused&&f.tick&&now>=f.tick&&now-f.tick<=150&&
        hand.gripValid&&hand.aimValid&&Rigid(hand.grip);
    void* owner=Soldier();void* seat=Value<void*>(Value<void*>(Player(),0x80),4);
    const bool allowed=enabled&&tracked&&f.hands[1].gripValid&&f.hands[1].aimValid&&
        Tuning().gunScopes&&Config().hands&&scopeAvailable&&!shellPairActive&&referenceValid&&LocalAlive()&&!MenuActive()&&
        owner&&(!seat||seat==owner)&&!InventoryStowed(owner)&&!reload.leftCarry&&!ReloadActive()&&!reload.actionPending&&
        contact.owner==owner&&contact.weapon&&contact.weapon==handWeapon&&
        Value<void*>(contact.weapon,0x28)==owner&&InventoryItem(owner,Value<int>(owner,0x1E0))==contact.weapon&&
        contact.origin==f.origin&&contact.frame<=f.id&&f.id-contact.frame<=2&&
        contact.tick&&now>=contact.tick&&now-contact.tick<=150;
    const bool nearOptic=allowed&&ScopeZoom::NearScope(Position(hand.grip),contact.rear,contact.front);
    if(scopeZoomInput.Press(tracked,allowed,nearOptic,hand.trigger,f.origin,f.tick)){
        unsigned count=0;const auto* options=LiveOptions(count);float values[LiveOptionCapacity]{};bool changed[LiveOptionCapacity]{};
        bool saved=false;float next=ScopeZoom::Next(Tuning().scopeMagnification);
        if(count<=LiveOptionCapacity)for(unsigned i=0;i<count;++i)if(!strcmp(options[i].section,"scopes")&&!strcmp(options[i].key,"magnification")){
            values[i]=next;changed[i]=true;saved=SaveLiveValues(values,changed);break;
        }
        if(saved)Runtime::Haptic(0,.20f,25);
        Log("SCOPE182 left-trigger scope zoom=%.0fx saved=%d; press consumed until release",next,saved?1:0);
    }
    return scopeZoomInput.consumed;
}
