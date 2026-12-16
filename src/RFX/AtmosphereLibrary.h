#pragma once
#include "Atmosphere.h"
#include "VrSettings.h"
#include <shellapi.h>
#pragma comment(lib,"shell32.lib")
namespace CleanVR { namespace Atmosphere {
struct Scenario {const char *mod,*level,*label;};
static const Scenario scenarios[]={
    {"dzb2","karkand_stormfront","Karkand Stormfront (DZB2)"},
    {"dzb2","daqing_dawn","Daqing Dawn (DZB2)"},
    {"dzb2","aix_hammer_down","Hammer Down (DZB2)"},
    {"xpack","night_flight","Night Flight (SF)"},
    {"xpack","devils_perch","Devil's Perch (SF)"},
    {"xpack","ghost_town","Ghost Town (SF)"},
    {"xpack","iron_gator","Iron Gator (SF)"},
    {"xpack","leviathan","Leviathan (SF)"},
    {"xpack","mass_destruction","Mass Destruction (SF)"},
    {"xpack","surge","Surge (SF)"},
    {"xpack","warlord","Warlord (SF)"}
};
constexpr int choiceCount=4+sizeof(scenarios)/sizeof(scenarios[0]);
inline bool Stamp(const std::string& path,unsigned long long size,unsigned long long time){
    WIN32_FILE_ATTRIBUTE_DATA s{};if(!GetFileAttributesExA(path.c_str(),GetFileExInfoStandard,&s))return false;
    const auto n=(static_cast<unsigned long long>(s.nFileSizeHigh)<<32)|s.nFileSizeLow;
    const auto t=(static_cast<unsigned long long>(s.ftLastWriteTime.dwHighDateTime)<<32)|s.ftLastWriteTime.dwLowDateTime;
    return n==size&&t==time;
}
inline std::string ActiveMod(){
    int argc=0;auto argv=CommandLineToArgvW(GetCommandLineW(),&argc);std::string mod="bf2";
    if(argv){
        for(int i=1;i+1<argc;++i)if(!_wcsicmp(argv[i],L"+modPath")){
            char path[1024]{};if(WideCharToMultiByte(CP_UTF8,0,argv[i+1],-1,path,sizeof(path),nullptr,nullptr))mod=Leaf(path);
        }
        LocalFree(argv);
    }
    return mod=="bf2_toy_soldiers"?"bf2":mod;
}
struct Library {
    std::string mod; std::vector<Map> maps; std::array<int,choiceCount> indices;
    Library(const std::string& game,const std::string& active):mod(active){
        indices.fill(-1);std::ifstream file(game+"bf2-vr-map-atmospheres.txt");maps=Catalog(file);
        for(int i=4;i<choiceCount;++i){
            const auto& s=scenarios[i-4];
            const bool sharedSF=mod=="bf2" && !strcmp(s.mod,"xpack");
            if(mod!=s.mod&&!sharedSF)continue;
            if(sharedSF){
                WIN32_FILE_ATTRIBUTE_DATA asset{};
                const auto path=game+"mods\\bf2\\Common\\Textures\\Sky\\bf2vr_sf_"+s.level+".dds";
                if(!GetFileAttributesExA(path.c_str(),GetFileExInfoStandard,&asset)||
                   (asset.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)||asset.nFileSizeLow<=128)continue;
            }
            const std::string dir=game+"mods\\"+s.mod+"\\";
            if(GetFileAttributesA((dir+"Mod.desc").c_str())==INVALID_FILE_ATTRIBUTES)continue;
            for(size_t j=0;j<maps.size();++j){
                const auto& m=maps[j];
                if(m.mod==s.mod&&m.name==s.level&&m.commonSize&&
                   Stamp(dir+"Common_client.zip",m.commonSize,m.commonTime)&&
                   Stamp(dir+"Levels\\"+m.name+"\\server.zip",m.levelSize,m.levelTime)){
                    indices[i]=(int)j;break;
                }
            }
        }
    }
    const Values* Custom(int i)const{
        return i>=4&&i<choiceCount&&indices[i]>=0?&maps[indices[i]].values:nullptr;
    }
    bool Available(int i)const{return (i>=0&&i<4)||Custom(i)!=nullptr;}
    int Next(int current,int direction)const{
        for(int i=0;i<choiceCount;++i){
            current=(current+direction+choiceCount)%choiceCount;if(Available(current))return current;
        }
        return 0;
    }
    const char* Key()const{return mod=="xpack"?"time_of_day_xpack":mod=="dzb2"?"time_of_day_dzb2":"time_of_day";}
};
inline const Library& Installed(){static const Library library(GamePath(),ActiveMod());return library;}
inline const char* TimeName(int value){
    static const char* const native[]={"Map default","Daylight","Dusk","Night"};
    if(value>=0&&value<4)return native[value];
    return Installed().Available(value)?scenarios[value-4].label:native[0];
}
}}
