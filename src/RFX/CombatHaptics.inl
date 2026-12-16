// Observes successful native projectile creation for local firing feedback.
// No native input, ammunition, projectile, damage or animation writes.
struct CombatContext {
    void* player=nullptr;void* owner=nullptr;void* weak=nullptr;void* seat=nullptr;
    void* definition=nullptr;void* weapon=nullptr;void* root=nullptr;void* rootWeak=nullptr;void* rootDefinition=nullptr;
    std::uint64_t origin=0,generation=0;ULONGLONG tick=0;
    bool mounted=false,support=false,firing=false,damage=false,shake=false;
};
SRWLOCK combatLock=SRWLOCK_INIT;
CombatContext combatContext{};CombatFeedback::Shots combatShots{};
FiringShake::Motion combatShake{};
CombatFeedback::Damage combatDamage{};CombatFeedback::Pulse combatPending[2]{};
ULONGLONG combatPendingTick=0;bool combatArmorProfile=false;
unsigned combatShotCount=0,combatDamageCount=0;
bool SameCombatContext(const CombatContext& a,const CombatContext& b){
    return a.player==b.player&&a.owner==b.owner&&a.weak==b.weak&&a.seat==b.seat&&
        a.definition==b.definition&&a.weapon==b.weapon&&a.root==b.root&&a.rootWeak==b.rootWeak&&a.rootDefinition==b.rootDefinition&&
        a.origin==b.origin&&a.generation==b.generation&&a.mounted==b.mounted;
}
bool LiveCombatContext(const CombatContext& c,ULONGLONG now){
    return c.player&&c.owner&&CombatFeedback::Recent(now,c.tick,150)&&
        Value<void*>(c.player,0xCC)==c.weak&&Value<void*>(c.weak,4)==c.owner&&
        Value<void*>(Value<void*>(c.player,0x80),4)==c.seat&&!Value<BYTE>(c.player,0xE8)&&
        Value<void*>(c.seat,0x14)==c.definition;
}
bool CombatWeaponOwned(const CombatContext& c,void* weapon){
    if(!weapon)return false;
    if(!c.mounted){
        if(!c.weapon||Value<void*>(c.weapon,0x28)!=c.owner||InventoryItem(c.owner,Value<int>(c.owner,0x1E0))!=c.weapon)return false;
        // An attached underbarrel launcher may be the firing object while
        // the rifle remains the inventory selection.
        void* node=weapon;
        for(unsigned depth=0;node&&node!=c.owner&&depth<12;++depth){
            if(node==c.weapon)return true;
            void* parent=Value<void*>(node,0x28);if(parent==node)return false;node=parent;
        }
        return false;
    }
    // Nearest PCO is authoritative, NOT the common hull. This excludes the
    // other gunner in the same helicopter/tank and every remote AI soldier.
    void* node=weapon;
    for(unsigned depth=0;node&&depth<24;++depth){
        if(node==c.seat)return true;
        if(Value<void*>(node)==game+0x4F2430||node==c.owner)return false;
        void* parent=Value<void*>(node,0x28);if(parent==node)return false;node=parent;
    }
    return false;
}
void CombatShotCreated(void* component,void* weapon,void* projectile){
    if(!projectile||!component||!weapon)return;
    const auto now=GetTickCount64();CombatContext context{};
    AcquireSRWLockShared(&combatLock);context=combatContext;ReleaseSRWLockShared(&combatLock);
    if((!context.firing&&!context.shake)||!LiveCombatContext(context,now)||!CombatWeaponOwned(context,weapon))return;
    // These interactions already have their own release/discharge/contact
    // feedback. Do not add a gun recoil pulse to them.
    if(!context.mounted&&(PhysicalConsumable(weapon)||
        weapon==InterlockedCompareExchangePointer(&knifeWeaponPublished,nullptr,nullptr)||
        weapon==InterlockedCompareExchangePointer(&defibWeaponPublished,nullptr,nullptr)))return;
    AcquireSRWLockExclusive(&combatLock);
    if(SameCombatContext(context,combatContext)){
        if(context.shake&&combatContext.shake)combatShake.Observe(reinterpret_cast<std::uintptr_t>(weapon),now,context.mounted);
        if(combatContext.firing){
            const auto pulse=combatShots.Observe(reinterpret_cast<std::uintptr_t>(weapon),now,context.mounted);
            if(pulse.ms){
                CombatFeedback::Merge(combatPending[1],pulse);
                if(context.mounted||context.support){auto left=pulse;left.strength*=context.mounted?.85f:.55f;CombatFeedback::Merge(combatPending[0],left);}
                combatPendingTick=now;++combatShotCount;
            }
        }
    }
    ReleaseSRWLockExclusive(&combatLock);
}
bool ReadCombatArmor(const CombatContext& c,void*& armor,float& health,float& maximum){
    if(!combatArmorProfile||!c.root||!c.rootDefinition||!VehicleObject(c.root)||Value<void*>(c.root,0x14)!=c.rootDefinition||
        (c.rootWeak&&Value<void*>(c.rootWeak,4)!=c.root))return false;
    armor=Value<void*>(c.root,0x3C);void* table=Value<void*>(armor);
    // Inspected native HUD VehicleArmor path (BF2+38AFF3): object+3C,
    // armor vfunc15 = current HP, vfunc33 = maximum HP. Read the exact
    // verified getter fields without making engine calls or writing memory.
    if(Value<void*>(table,0x3C)!=game+0x2893E0||Value<void*>(table,0x84)!=game+0x285A50||
        Value<void*>(armor,0x0C)!=c.root)return false;
    return Read(armor,0x10,health)&&Read(Value<void*>(armor,8),0xC8,maximum);
}
void ClearCombat(){
    AcquireSRWLockExclusive(&combatLock);
    combatContext={};combatShake={};combatShots={};combatDamage={};combatPending[0]={};combatPending[1]={};combatPendingTick=0;
    ReleaseSRWLockExclusive(&combatLock);
}
void UpdateCombat(const Runtime::Frame& f){
    if(!f.valid||!f.focused||!LocalAlive()){ClearCombat();return;}
    const auto tune=Tuning();CombatContext next{};next.player=Player();next.weak=Value<void*>(next.player,0xCC);
    next.owner=Value<void*>(next.weak,4);next.seat=Value<void*>(Value<void*>(next.player,0x80),4);
    next.definition=Value<void*>(next.seat,0x14);next.origin=f.origin;next.generation=referenceGeneration;next.tick=GetTickCount64();
    next.damage=tune.vehicleDamageHaptics;
    if(!next.owner||!next.seat||!next.definition){ClearCombat();return;}
    if(next.seat!=next.owner){
        // ReadVehicle is also used by vehicle input; it is bounded to this
        // occupied hierarchy. No map-wide vehicle scan or weapon-name list.
        VehicleSample sample{};if(!ReadVehicle(sample)){ClearCombat();return;}
        next.mounted=!sample.personalWeapon;next.root=sample.root;next.rootWeak=Value<void*>(next.root,0x7C);next.rootDefinition=Value<void*>(next.root,0x14);
    }
    if(!next.mounted){
        next.weapon=InventoryItem(next.owner,Value<int>(next.owner,0x1E0));
        AcquireSRWLockShared(&fireLock);
        next.support=fire.owner==next.owner&&fire.weapon==next.weapon&&fire.origin==f.origin&&
            CombatFeedback::Recent(next.tick,fire.tick,150)&&fire.supporting;
        ReleaseSRWLockShared(&fireLock);
    }
    next.firing=next.mounted?tune.vehicleFiringHaptics:tune.firingHaptics;
    next.shake=next.mounted?(tune.vehicleCameraShake&&tune.vehicleCameraShakeStrength>0):
        (tune.firingCameraShake&&tune.firingCameraShakeStrength>0);
    void* armor=nullptr;float health=0,maximum=0;
    const bool armorValid=next.damage&&ReadCombatArmor(next,armor,health,maximum);
    CombatFeedback::Pulse output[2]{};unsigned shots=0,damageCount=0;
    AcquireSRWLockExclusive(&combatLock);
    if(!SameCombatContext(next,combatContext)){
        combatShake={};combatShots={};combatDamage={};combatPending[0]={};combatPending[1]={};combatPendingTick=0;
    }
    if(!next.shake||!combatContext.shake)combatShake={};
    if(next.firing&&CombatFeedback::Recent(next.tick,combatPendingTick,150)){
        const float strength=next.mounted?tune.vehicleHapticStrength:tune.handheldHapticStrength;
        output[0]=CombatFeedback::Strength(combatPending[0],strength);output[1]=CombatFeedback::Strength(combatPending[1],strength);
    }
    combatPending[0]={};combatPending[1]={};combatPendingTick=0;combatContext=next;
    // Weak handles are lazy on some native objects. Without one, the exact
    // root + template + armor identity and live occupied-seat chain still
    // bound the sample; no handle allocation or engine write is necessary.
    const auto damage=combatDamage.Observe(reinterpret_cast<std::uintptr_t>(next.root),reinterpret_cast<std::uintptr_t>(next.rootWeak?next.rootWeak:next.rootDefinition),
        reinterpret_cast<std::uintptr_t>(armor),health,maximum,next.tick,armorValid);
    if(damage.ms){const auto scaled=CombatFeedback::Strength(damage,tune.damageHapticStrength);CombatFeedback::Merge(output[0],scaled);CombatFeedback::Merge(output[1],scaled);++combatDamageCount;}
    shots=combatShotCount;damageCount=combatDamageCount;
    ReleaseSRWLockExclusive(&combatLock);
    for(int h=0;h<2;++h)if(f.hands[h].gripValid&&output[h].ms)Runtime::CombatHaptic(h,output[h].strength,output[h].ms,output[h].damage);
    // A few setup/event summaries aid community reports, not per-frame logs.
    static ULONGLONG reportTick=0;static unsigned previousShots=0,previousDamage=0;
    if(next.tick-reportTick>=10000&&(shots!=previousShots||damageCount!=previousDamage)){
        reportTick=next.tick;previousShots=shots;previousDamage=damageCount;
        Log("HAPTIC171 confirmed-shot pulses=%u vehicle-damage pulses=%u armorReadable=%d",previousShots,previousDamage,armorValid?1:0);
    }
}
// Sample once for the complete stereo pair. Only final render eye matrices
// consume this offset; the native camera, launch pose and XR tracking do not.
FiringShake::Kick SampleFiringCameraShake(const Runtime::Frame& f,bool allowed){
    const auto tune=Tuning();FiringShake::Kick result{};
    AcquireSRWLockExclusive(&combatLock);
    const auto& c=combatContext;
    const bool enabled=c.mounted?tune.vehicleCameraShake:tune.firingCameraShake;
    const float strength=c.mounted?tune.vehicleCameraShakeStrength:tune.firingCameraShakeStrength;
    if(allowed&&f.valid&&f.focused&&LocalAlive()&&enabled&&
       strength>0&&c.shake&&c.origin==f.origin&&c.generation==referenceGeneration&&
       LiveCombatContext(c,GetTickCount64())&&(c.mounted||CombatWeaponOwned(c,c.weapon)))
        result=combatShake.Sample(f.tick,strength);
    else combatShake={};
    ReleaseSRWLockExclusive(&combatLock);return result;
}
void InstallCombatFeedback(){
    const BYTE current[]={0xD9,0x41,0x10,0xC3};
    const BYTE maximum[]={0x8B,0x41,8,0xD9,0x80,0xC8,0,0,0,0xC3};
    combatArmorProfile=Match(game+0x2893E0,current,sizeof(current))&&Match(game+0x285A50,maximum,sizeof(maximum));
    Log("HAPTIC171 vehicle armor read profile=%d; confirmed projectile observer; no input/physics changes",combatArmorProfile?1:0);
}
