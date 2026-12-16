#pragma once
#include <cmath>

namespace CleanVR { namespace ModelDetail {
// Updated only by the existing settings cache, never by a new polling loop.
struct Preference { bool enabled=false; float distance=2.f; bool scenery=false; float sceneryDistance=2.f; bool highestModels=false; bool highestScenery=false; bool viewDistance=false; float viewDistanceScale=2.f; };
inline Preference& Saved(){static Preference preference;return preference;}
inline Preference& Preview(){static Preference preference;return preference;}
inline bool& PreviewActive(){static bool active=false;return active;}
inline const Preference& Requested(){return PreviewActive()?Preview():Saved();}
inline void Configure(bool enabled,float distance){
    auto& p=Saved();p.enabled=enabled;
    p.distance=std::isfinite(distance)&&distance>=1.f&&distance<=4.f?distance:2.f;
}
inline void ConfigureScenery(bool enabled,float distance){
    auto& p=Saved();p.scenery=enabled;
    p.sceneryDistance=std::isfinite(distance)&&distance>=1.f&&distance<=4.f?distance:2.f;
}
inline void ConfigureViewDistance(bool enabled,float scale){Saved().viewDistance=enabled;Saved().viewDistanceScale=std::isfinite(scale)&&scale>=1&&scale<=4?scale:2.f;}
inline void ConfigureHighest(bool models,bool scenery){Saved().highestModels=models;Saved().highestScenery=scenery;}
inline void LivePreview(bool models,float modelDistance,bool scenery,float sceneryDistance,bool highestModels=false,bool highestScenery=false,bool viewDistance=false,float viewDistanceScale=2.f){
    Preview()={models,modelDistance,scenery,sceneryDistance,highestModels,highestScenery,viewDistance,viewDistanceScale};PreviewActive()=true;
}
inline void EndPreview(){PreviewActive()=false;}

// Cover the finite terrain bounds, with every visible point inside the first
// native morph band's start. Native per-view selection/blending stays intact.
inline int FullTerrainDistance(float minX,float minZ,float maxX,float maxZ,float eyeX,float eyeZ,float bias,float cameraScale,float morphStart){
    const float input[]={minX,minZ,maxX,maxZ,eyeX,eyeZ,bias,cameraScale,morphStart};
    for(float f:input)if(!std::isfinite(f))return 0;
    if(minX>=maxX||minZ>=maxZ||maxX-minX>65536.f||maxZ-minZ>65536.f||cameraScale<=.001f||morphStart<=.001f)return 0;
    const double dx=std::fmax(std::fabs(double(eyeX)-minX),std::fabs(double(eyeX)-maxX));
    const double dz=std::fmax(std::fabs(double(eyeZ)-minZ),std::fabs(double(eyeZ)-maxZ));
    const double farthest=std::sqrt(dx*dx+dz*dz)+std::fabs(double(bias))+64.;
    const double factor=std::fmin(double(morphStart),1.0)*.5;
    const double wanted=std::ceil(farthest/(factor*double(cameraScale)*.75))+2.;
    const double effective=wanted*double(cameraScale)*.75;
    // Well below signed native integer overflow, including 3*distance in the
    // alternate native cullers. Invalid/unbounded custom maps retain normal LOD.
    if(wanted<1.||wanted>16000000.||effective>16000000.)return 0;
    return static_cast<int>(wanted);
}

// BF2's two native distance thresholds are scaled just for a scene render.
// No object iteration, forced mesh/geometry index, camera/FOV, or quality-LOD
// shader/material change. Restore exact incoming floats, including mod values.
class Override {
    float* fields=nullptr;
    float original[2]{};
public:
    Override(float* native,bool enabled,float multiplier){
        if(!enabled||!native||!std::isfinite(multiplier)||multiplier<1.f||multiplier>4.f||multiplier==1.f)return;
        const float a=native[0],b=native[1];
        const float x=a*multiplier,y=b*multiplier;
        if(!std::isfinite(a)||!std::isfinite(b)||a<=0.f||b<=0.f||!std::isfinite(x)||!std::isfinite(y))return;
        original[0]=a;original[1]=b;fields=native;
        native[0]=x;native[1]=y;
    }
    ~Override(){if(fields){fields[0]=original[0];fields[1]=original[1];}}
    bool Active()const{return fields!=nullptr;}
    Override(const Override&)=delete;
    Override& operator=(const Override&)=delete;
};

class SceneryOverride {
    float* field=nullptr;float original=0;
    int* terrain=nullptr;int originalTerrain=0;
public:
    // Native terrain update derives its geometry distance AND morph shader
    // coefficients from +18 every view. Changing it here preserves that single
    // source of truth, including the dirty-cache detection when switching Off.
    SceneryOverride(float* staticScale,int* terrainDistance,bool enabled,float multiplier){
        if(!enabled||!std::isfinite(multiplier)||multiplier<=1.f||multiplier>4.f)return;
        if(staticScale){const float v=*staticScale,x=v*multiplier;
            if(std::isfinite(v)&&v>0.f&&std::isfinite(x)){field=staticScale;original=v;*field=x;}}
        if(terrainDistance){const int v=*terrainDistance;
            if(v>0&&v<=1000){const int x=static_cast<int>(std::fmin(1000.f,v*multiplier));
                if(x!=v){terrain=terrainDistance;originalTerrain=v;*terrain=x;}}}
    }
    ~SceneryOverride(){if(field)*field=original;if(terrain)*terrain=originalTerrain;}
    bool StaticActive()const{return field!=nullptr;}
    bool TerrainActive()const{return terrain!=nullptr;}
    SceneryOverride(const SceneryOverride&)=delete;
    SceneryOverride& operator=(const SceneryOverride&)=delete;
};
}}
