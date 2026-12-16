#include "LiveSettings.h"
#include "AtmosphereLibrary.h"
#include <cstddef>
#include <cstdio>
#include <cmath>
#include <cstring>
namespace CleanVR { namespace {
#define VR_OPTION(page,member,toggle,section,key,label,help,lo,hi,step,initial) \
    {page,toggle,section,key,label,help,(float)lo,(float)hi,(float)step,(float)initial,offsetof(TuneSettings,member)},
const LiveOption options[]={
#include "LiveSettingsCatalog.inl"
};
#undef VR_OPTION
constexpr unsigned count=sizeof(options)/sizeof(options[0]);
static_assert(count<=LiveOptionCapacity,"Live option storage must hold the complete settings catalog");
}
const LiveOption* LiveOptions(unsigned& n){n=count;return options;}
float LiveValue(unsigned index){
    if(index>=count)return 0;const auto t=Tuning();const auto& o=options[index];
    const auto p=reinterpret_cast<const unsigned char*>(&t)+o.offset;
    return o.toggle?(*reinterpret_cast<const bool*>(p)?1.f:0.f):*reinterpret_cast<const float*>(p);
}
bool SaveLiveValues(const float* values,const bool* changed){
    if(!values||!changed)return false;bool any=false;
    for(unsigned i=0;i<count;++i)if(changed[i]){
        any=true;const auto& o=options[i];const float v=values[i];
        if(!std::isfinite(v)||v<o.minimum||v>o.maximum||(!strcmp(o.key,"time_of_day")&&!Atmosphere::Installed().Available((int)v))||(o.toggle&&v!=0&&v!=1)||
            ((!strcmp(o.key,"time_of_day")||!strcmp(o.key,"weather_visibility")||!strcmp(o.key,"turret_control")||!strcmp(o.key,"driving_throttle")||!strcmp(o.key,"sniper_reticle_style")||!strcmp(o.key,"sniper_camera_style"))&&v!=std::round(v)))return false;
    }
    if(!any)return true;
    char path[MAX_PATH];sprintf_s(path,"%svr_stereo.ini",GamePath());
    static bool backedUp=false;
    if(!backedUp){
        if(GetFileAttributesA(path)!=INVALID_FILE_ATTRIBUTES){
            SYSTEMTIME t;GetLocalTime(&t);char backup[MAX_PATH];
            sprintf_s(backup,"%svr_stereo.ini.before-r44-%04u%02u%02u-%02u%02u%02u-%03u.bak",GamePath(),t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds);
            if(!CopyFileA(path,backup,TRUE)){Log("SETTINGS44 backup failed error=%lu",GetLastError());return false;}
        }
        backedUp=true;
    }
    bool ok=true;
    for(unsigned i=0;i<count;++i)if(changed[i]){
        char value[32];sprintf_s(value,"%.4f",values[i]);
        const char* key=!strcmp(options[i].key,"time_of_day")?Atmosphere::Installed().Key():options[i].key;
        if(!strcmp(key,"on_foot_scale"))key=ToyOnFootKey();
        // Freeze the legacy shared choice before changing the handheld switch,
        // so an unmigrated vehicle preference cannot change with it.
        if(!strcmp(options[i].section,"haptics")&&!strcmp(key,"firing")){
            char prior[16];GetPrivateProfileStringA("haptics","vehicle_firing","",prior,sizeof(prior),path);
            if(!prior[0]&&!WritePrivateProfileStringA("haptics","vehicle_firing",GetPrivateProfileIntA("haptics","firing",1,path)?"1":"0",path)){ok=false;break;}
        }
        // Old runtimes can still read a sensible choice after a rollback.
        if(!strcmp(key,"turret_control")&&!WritePrivateProfileStringA("vehicle","head_aim",values[i]==1.f?"0":"1",path)){ok=false;break;}
        if(values[i]>.5f&&(!strcmp(key,"snap_turn")||!strcmp(key,"smooth_turn"))){
            const char* opposite=!strcmp(key,"snap_turn")?"smooth_turn":"snap_turn";
            if(!WritePrivateProfileStringA("input",opposite,"0",path)){ok=false;break;}
        }
        if(!WritePrivateProfileStringA(options[i].section,key,value,path)){
            Log("SETTINGS44 save failed key=%s error=%lu",options[i].key,GetLastError());ok=false;break;
        }
    }
    InvalidateTuning();return ok;
}
}
