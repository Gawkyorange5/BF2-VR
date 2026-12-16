#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <cctype>
namespace CleanVR { namespace Atmosphere {
enum { Sky,Cloud1,Cloud2,Flare,SkyLight,Ambient,Sun,StaticSun,StaticSky,EffectSun,TreeSun,TreeSky,TerrainSun,TerrainGI,FogColor,FogRange,Count };
using Values=std::array<std::string,Count>;
static const char* const commands[Count]={
    "Skydome.skyTexture","Skydome.hasCloudLayer","Skydome.hasCloudLayer2","Skydome.flareDirection",
    "Lightmanager.skycolor","Lightmanager.ambientcolor","Lightmanager.sunColor","Lightmanager.staticSunColor",
    "Lightmanager.staticSkyColor","Lightmanager.effectSunColor","Lightmanager.treeSunColor","Lightmanager.treeSkyColor",
    "terrain.sunColor","terrain.GIColor","Renderer.fogColor","Renderer.fogStartEndAndBase"
};
// Dalian and Sharqi supply the daylight and dusk values. Night uses Night
// Flight lighting and a skydome texture available in BF2's base archive.
static const char* const presets[3][FogRange]={
    {"common\\textures\\sky\\dalian","0","0","0.38/-0.72/-0.57","0.541177/0.694118/0.94902","0.9/0.9/0.9","1.4/1.2/1.05","0.84/0.74/0.64","0.55/0.60/0.66","0.95/0.92/0.88","0.80/0.70/0.60","0.55/0.60/0.65","1.89/1.44/1.09","0.58/0.66/0.86","177/185/197"},
    {"common\\textures\\sky\\SharqiSunset06","0","0","0/0/0","0.3/0.45/0.7","0.666667/0.666667/0.701961","1/0.85/0.7","0.86/0.67/0.42","0.34/0.40/0.46","0.91/0.86/0.79","0.76/0.60/0.36","0.51/0.71/0.92","1.74/1.32/0.75","0.51/0.61/0.73","190/183/175"},
    {"common\\textures\\sky\\skyNight01","0","0","0/0/0","0.2/0.25/0.35","0.12/0.15/0.22","0.2/0.25/0.35","0/0/0","0.25/0.27/0.31","0.20/0.20/0.20","0.1/0.1/0.1","0.1/0.1/0.1","0/0/0","0.40/0.40/0.45","8/12/24"}
};
inline bool Vector(const std::string& text,float* out,int n){
    const char* p=text.c_str();
    for(int i=0;i<n;++i){
        char* end=nullptr;const float v=std::strtof(p,&end);
        if(p==end||!std::isfinite(v)||std::abs(v)>100000.f)return false;
        out[i]=v;
        if(i+1==n)return *end==0;
        if(*end!='/')return false;
        p=end+1;
    }
    return false;
}
inline bool Valid(int field,const std::string& value){
    if(value.empty()||value.size()>180)return false;
    if(field==Sky)return value.find_first_of("/\\")!=std::string::npos&&value.find("..")==std::string::npos&&
        value.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_./\\-")==std::string::npos;
    if(field==Cloud1||field==Cloud2)return value=="0"||value=="1";
    float v[4];return Vector(value,v,field==FogRange?4:3);
}
inline std::string Leaf(std::string s){
    const auto first=s.find_first_not_of(" \t\r\n\""),last=s.find_last_not_of(" \t\r\n\"/\\");
    if(first==s.npos||last==s.npos||last<first)return {};
    s=s.substr(first,last-first+1);
    auto sep=s.find_last_of("/\\");if(sep!=s.npos)s.erase(0,sep+1);
    std::transform(s.begin(),s.end(),s.begin(),[](unsigned char c){return (char)std::tolower(c);});return s;
}
struct Map { std::string mod,name; Values values; unsigned long long commonSize=0,commonTime=0,levelSize=0,levelTime=0; };
inline std::vector<Map> Catalog(std::istream& input){
    std::vector<Map> maps;std::string line;
    while(std::getline(input,line)){
        if(line.size()>8192)continue;
        if(!line.empty()&&line.back()=='\r')line.pop_back();
        std::istringstream row(line);Map m;
        if(!std::getline(row,m.mod,'|')||!std::getline(row,m.name,'|'))continue;
        m.mod=Leaf(m.mod);m.name=Leaf(m.name);
        for(int i=0;i<Count;++i){std::string v;std::getline(row,v,'|');if(Valid(i,v))m.values[i]=v;}
        char sep=0;
        if(!(row>>m.commonSize>>sep)||sep!='|'||!(row>>m.commonTime>>sep)||sep!='|'||
           !(row>>m.levelSize>>sep)||sep!='|'||!(row>>m.levelTime))m.commonSize=0;
        maps.push_back(m);
    }
    return maps;
}
inline Values Resolve(const std::vector<Map>& maps,const std::string& mod,const std::string& level,const float* fog){
    std::vector<const Map*> candidates;
    for(const auto& m:maps){
        if(m.mod!=mod&&m.mod!="bf2")continue;
        if(!level.empty()&&m.name!=level)continue;
        if(level.empty()){
            float f[4];if(!fog||!Vector(m.values[FogRange],f,4))continue;
            bool match=true;for(int i=0;i<4;++i)if(!std::isfinite(fog[i])||std::abs(f[i]-fog[i])>.02f)match=false;
            if(!match)continue;
        }
        candidates.push_back(&m);
    }
    if(!level.empty()&&std::any_of(candidates.begin(),candidates.end(),[&](const Map* p){return p->mod==mod;}))
        candidates.erase(std::remove_if(candidates.begin(),candidates.end(),[&](const Map* p){return p->mod!=mod;}),candidates.end());
    Values v{};if(candidates.empty())return v;
    v=candidates.front()->values;
    for(const Map* p:candidates)for(int i=0;i<Count;++i)if(v[i]!=p->values[i])v[i].clear();
    return v;
}
inline Values Select(const Values& base,int time,int weather,const Values* custom=nullptr){
    Values v=base;
    if(time>=1&&time<=3)for(int i=0;i<FogRange;++i)if(!base[i].empty())v[i]=presets[time-1][i];
    if(time>=4&&custom)for(int i=0;i<FogRange;++i)if(!base[i].empty()&&!(*custom)[i].empty())v[i]=(*custom)[i];
    if(weather>0&&weather<3&&!base[FogColor].empty()){
        static const char* const colors[2][4]={{"176/181/184","176/181/184","152/145/145","18/23/32"},{"163/135/86","163/135/86","141/104/70","30/25/24"}};
        int tint=time>=0&&time<=3?time:0;
        if(!tint){
            float rgb[3];if(Vector(v[FogColor],rgb,3)){
                const float light=.2126f*rgb[0]+.7152f*rgb[1]+.0722f*rgb[2];
                if(light<60.f)tint=3;
            }
        }
        v[FogColor]=colors[weather-1][tint];
    }
    return v;
}
inline bool WeatherRange(int weather,float start,float end,float& a,float& b){
    if((weather!=1&&weather!=2)||!std::isfinite(start)||!std::isfinite(end)||start<0||end<=start)return false;
    a=0.f;b=std::min(end,weather==1?120.f:75.f);return true;
}
}}
