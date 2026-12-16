#pragma once
#include "AtmosphereLibrary.h"
#include <array>
#include <vector>
#include <cstdint>
#include <cstdio>
#include <map>

namespace CleanVR { namespace WeaponOptics {
struct Sight {const char *name,*label;float mountY,mountZ;int art,kind;bool receiver;};
static const Sight sights[]={
 {"","Factory",0,0,0,0,false},
 {"usrif_m4","M4 reflex",.055f,.040f,2,2,true},
 {"rurrif_ak74u","AK-74U reflex",.054f,-.026f,2,2,true},
 {"usrif_fnscarl","SCAR-L reflex",.072f,-.052f,2,2,true},
 {"usrif_fnscarh","SCAR-H reflex (SF)",.072f,-.052f,2,2,true},
 {"eurif_fnp90","P90 reflex",.076f,.125f,2,2,false},
 {"usrif_sa80","L85 SUSAT",.046f,-.049f,7,1,true},
 {"sasrif_fn2000","F2000 rifle scope",.091f,.016f,5,1,false},
 {"usrif_m24","M24 sniper scope",.042f,-.082f,6,0,true},
 {"gbrif_l96a1","L96A1 sniper scope",.044f,-.128f,3,0,true},
 {"ussni_m95_barret","M95 sniper scope",.063f,-.029f,9,0,true},
 {"rurif_dragunov","SVD scope",.051f,-.072f,4,0,true},
 {"chsni_type88","Type 88 scope",.049f,-.002f,1,0,true},
 {"usrif_m24","M24 sniper scope (SF)",.042f,-.082f,12,0,false},
 {"rurif_dragunov","SVD scope (SF)",.051f,-.072f,11,0,false},
#include "PrimaryOpticNames.inl"
};
constexpr int count=sizeof(sights)/sizeof(*sights);
inline int Model(int id){return id==13?8:id==14?11:id;}
inline int Find(const std::string& name){for(int i=1;i<count;i++)if(Model(i)==i&&name==sights[i].name)return i;return 0;}
struct Vertex {float x,y,z;uint32_t color;float u,v;};
struct Section {unsigned vertices=0,triangles=0;int texture=-1;bool untouched=false;std::vector<unsigned short> keep;std::vector<Vertex> housing;};
struct Asset {std::vector<Section> sections;bool donor=false,receiver=false;float mount[3]{};std::vector<std::array<float,16>> rest;};
struct FitOffset {
 std::array<int,3> mm{};
 bool loaded=false;
};
struct Catalog {
 std::array<Asset,count> assets;
 std::array<int,count> choices{};
 bool expansion=false,enabled=false;
 std::string ini,fitSection;
 std::map<std::pair<int,int>,FitOffset> fits;
 std::vector<std::vector<unsigned char>> textures;
 bool dz=false;
 static uint32_t Number(std::istream& in){uint32_t n=0;if(!in.read((char*)&n,4))throw 1;return n;}
 template<class T> static void Array(std::istream& in,std::vector<T>& v,unsigned n,unsigned limit){
    if(n>limit)throw 1;v.resize(n);if(n&&!in.read((char*)v.data(),n*sizeof(T)))throw 1;
 }
 Catalog(const std::string& root,const std::string& mod){
    dz=mod=="dzb2";
    if(mod!="bf2"&&mod!="xpack"&&!dz)return;
    ini=root+"vr_stereo.ini";const auto section="weapon_optics_"+mod;fitSection=section+"_fit";
    std::ifstream in(root+(dz?"bf2-vr-dzb2-optics.bin":"bf2-vr-weapon-optics.bin"),std::ios::binary);
    if(!in)return;
    auto hasMod=[&](const std::string& m){return GetFileAttributesA((root+"mods/"+m+"/Mod.desc").c_str())!=INVALID_FILE_ATTRIBUTES;};
    if(!hasMod(mod))return;
    try {
     if(Number(in)!=0x3354504f)return;
     const auto files=Number(in);if(!files||files>64)return;
     std::vector<bool> valid(files);
     for(unsigned i=0;i<files;++i){
      std::vector<char> path;Array(in,path,Number(in),260);
      uint64_t size=0,time=0;in.read((char*)&size,8);in.read((char*)&time,8);
      std::string rel(path.begin(),path.end());
      if(rel.rfind("mods/",0)!=0||rel.find("..")!=std::string::npos)return;
      valid[i]=size&&Atmosphere::Stamp(root+rel,size,time);
      if(!dz&&rel=="mods/xpack/Objects_client.zip")expansion=valid[i]&&hasMod("xpack");
     }
     const auto records=Number(in);if(records>count*2)return;
     for(unsigned i=0;i<records;i++){
      const auto id=Number(in),src=Number(in),sf=Number(in);
      if(!id||id>=count||src>=files)return;
      Asset a;a.donor=in.get()==1;a.receiver=in.get()==1;
      if(!in.read((char*)a.mount,sizeof(a.mount)))throw 1;
      Array(in,a.rest,Number(in),32);
      const auto sections=Number(in);if(!sections||sections>32)throw 1;
      for(unsigned j=0;j<sections;j++){
       Section s;s.vertices=Number(in);s.triangles=Number(in);s.texture=(int)Number(in);
       if(s.vertices>65535||s.triangles>150000)throw 1;
       const auto kept=Number(in);s.untouched=kept==0xffffffffu;
       if(!s.untouched)Array(in,s.keep,kept,s.triangles*3);
       Array(in,s.housing,Number(in),s.triangles*3);
       if(s.keep.size()%3||s.housing.size()%3||s.keep.size()+s.housing.size()>3*s.triangles)throw 1;
       for(const auto index:s.keep)if(index>=s.vertices)throw 1;
       a.sections.push_back(std::move(s));
      }
      // The G36E has an SF mesh override. BF2 must use its base geometry
      // while still being able to choose distinct sights supplied by SF.
      if(valid[src]&&(!sf||expansion)&&(mod=="xpack"||assets[id].sections.empty()))assets[id]=std::move(a);
     }
     const auto total=Number(in);if(total>count*4)throw 1;
     textures.resize(total);
     for(unsigned i=0;i<total;i++){
      const auto src=Number(in);if(src>=files)throw 1;
      Array(in,textures[i],Number(in),32*1024*1024);
      if(textures[i].size()<128||memcmp(textures[i].data(),"DDS ",4))throw 1;
      if(!valid[src])textures[i].clear();
     }
     for(auto& asset:assets)for(const auto& part:asset.sections){
      if(!part.housing.empty()&&(part.texture<0||(unsigned)part.texture>=total||textures[part.texture].empty()))asset.donor=false;
     }
     enabled=true;
     for(int h=1;h<count;h++)if(Receiver(h)){
      const int id=GetPrivateProfileIntA(section.c_str(),sights[h].name,0,ini.c_str());
      if(Available(id)&&id!=h)choices[h]=id;
     }
    }catch(...){enabled=false;}
 }
 bool Available(int i)const{return i==0||(enabled&&i>0&&i<count&&(Model(i)==i||expansion)&&assets[Model(i)].donor);}
 bool Receiver(int h)const{return enabled&&h>0&&h<count&&assets[h].receiver;}
 int EquippedSight(int h)const{return Receiver(h)&&Available(choices[h])?choices[h]:0;}
 // Sight IDs are the persistent selector IDs. SF variants can share geometry
 // but keep independent fit preferences on the same receiver.
 std::string FitKey(int h,int d)const{return std::string(sights[h].name)+"."+std::to_string(d);}
 static int LimitFit(int mm){return std::max(-50,std::min(50,mm));}
 const std::array<int,3>& Fit(int h,int d){
    auto& fit=fits[{h,d}];
    if(!fit.loaded){
      char value[64]{};std::array<int,3> read{};
      GetPrivateProfileStringA(fitSection.c_str(),FitKey(h,d).c_str(),"",value,sizeof(value),ini.c_str());
      if(sscanf_s(value,"%d,%d,%d",&read[0],&read[1],&read[2])==3)
        for(int axis=0;axis<3;axis++)fit.mm[axis]=LimitFit(read[axis]);
      fit.loaded=true;
    }
    return fit.mm;
 }
 bool SaveFit(int h,int d,std::array<int,3> mm){
    if(!Receiver(h)||d==0||!Available(d))return false;
    for(auto& axis:mm)axis=LimitFit(axis);
    auto& fit=fits[{h,d}];fit.mm=mm;fit.loaded=true;
    char value[48];sprintf_s(value,"%d,%d,%d",mm[0],mm[1],mm[2]);
    return WritePrivateProfileStringA(fitSection.c_str(),FitKey(h,d).c_str(),
      (mm[0]||mm[1]||mm[2])?value:nullptr,ini.c_str())!=0;
 }
 int Next(int h,int direction)const{
    if(!Receiver(h))return 0;
    int i=choices[h];do {i=(i+direction+count)%count;}while(!Available(i)||i==h);
    return i;
 }
};
inline Catalog& Installed(){static Catalog c(GamePath(),Atmosphere::ActiveMod());return c;}
}}

