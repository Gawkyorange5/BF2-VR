// Shared flight/view/audio lifecycle with tanks; independently enabled.
bool SniperCinematicBodyRequested(){return shellPairActive&&shellFlight.context.infantry&&shellFlight.cinematic;}
bool SniperProfileMatches(const char* weapon,const char* projectile,bool* marker=nullptr){
    struct Entry{const char* weapon;const char* projectile;bool marker;};
    static const Entry entries[]={
#include "SniperCameraProfiles.inl"
    };
    for(const auto& e:entries)if(!strcmp(weapon,e.weapon)&&(!projectile||!strcmp(projectile,e.projectile))){if(marker)*marker=e.marker;return true;}
    return false;
}
bool ShellProjectileName(void* definition,char (&name)[80]){
    if(VehicleTemplateName(definition,name))return true;
    // DZB2 uses caliber names such as 7.62x51mm_sni. Keep the existing
    // vehicle/name parser unchanged; allow punctuation only in this read.
    if(Value<void*>(Value<void*>(definition),10*4)!=game+0x25DDD0)return false;
    const unsigned n=Value<unsigned>(definition,0x20),cap=Value<unsigned>(definition,0x24);
    if(!n||n>=sizeof(name)||cap<n||cap>4096)return false;
    const char* data=cap<16?static_cast<const char*>(definition)+0x10:Value<const char*>(definition,0x10);
    if(!Copy(name,data,n+1)||name[n])return false;
    for(unsigned i=0;i<n;++i){char& c=name[i];if(c>='A'&&c<='Z')c+=32;
        if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='.'||c=='-'))return false;}
    return true;
}
bool SniperContext(ShellContext& c){
    c.player=Player();c.ownerWeak=Value<void*>(c.player,0xCC);c.owner=Value<void*>(c.ownerWeak,4);
    c.seat=Value<void*>(Value<void*>(c.player,0x80),4);
    if(!c.owner||c.seat!=c.owner||!VehicleObject(c.owner))return false;
    c.weapon=InventoryItem(c.owner,Value<int>(c.owner,0x1E0));
    if(!c.weapon||Value<void*>(c.weapon,0x28)!=c.owner)return false;
    c.seatDefinition=c.rootDefinition=Value<void*>(c.owner,0x14);c.root=c.owner;
    c.infantry=c.eligible=true;strcpy_s(c.rootName,"sniper");return true;
}
bool SniperCinematicWarmRequested(){
    if(!Tuning().sniperBulletCamera||Tuning().sniperCameraStyle<.5f||shellPairActive)return false;
    ShellContext c{};char name[80]{};
    return SniperContext(c)&&VehicleTemplateName(Value<void*>(c.weapon,0x14),name)&&SniperProfileMatches(name,nullptr);
}
Mat SniperFollowPose(const Mat& rail,Vec bullet){
    const Vec right=Row(rail,0),forward=Row(rail,2);
    Mat result=Facing(Identity(),Sub(Scale(forward,3.f),right));
    SetPosition(result,Add(bullet,Add(Scale(right,.25f),Scale(forward,-.75f))));
    return result;
}
