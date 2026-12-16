#pragma once
#include "VrPoseMath.h"
#include <cmath>
namespace CleanVR { namespace VehicleCameras {
struct Placement {
    bool enabled=false, level=false;
    float value[6]{}; // right, up, forward (metres), yaw, pitch up, clockwise roll (degrees)
};
struct View {
    char model[80]{}, seat[80]{}, camera[80]{},modelLabel[96]{},seatLabel[80]{};
    int slot=-1,mode=-1;
    Placement placement{};
};
inline const char* ModeName(int mode){
    static const char* const names[]={"First person","Inside","Nose","Chase","Front chase","Fly-by","Trace","External trace"};
    return mode>=0&&mode<8?names[mode]:"Seat view";
}
inline Mat Display(const Placement& p,const Mat& native,const Mat& attachment,const Mat& hull,float size){
    if(!p.enabled)return native;
    const float deg=.01745329252f;
    const float tilt=p.value[4]*deg, roll=p.value[5]*deg;
    Mat pitch=Identity(),bank=Identity();
    pitch.m[1][1]=pitch.m[2][2]=std::cos(tilt);pitch.m[2][1]=std::sin(tilt);pitch.m[1][2]=-pitch.m[2][1];
    bank.m[0][0]=bank.m[1][1]=std::cos(roll);bank.m[0][1]=-std::sin(roll);bank.m[1][0]=-bank.m[0][1];
    Mat frame=Mul(Mul(Mul(bank,pitch),Yaw(p.value[3]*deg)),p.level?hull:native);
    Vec delta=Scale({p.value[0],p.value[1],p.value[2]},size);
    SetPosition(frame,Add(Position(native),Direction(delta,attachment)));
    return frame;
}
} }

