#pragma once
#include <cmath>

namespace CleanVR { namespace ViewDistance {
struct Plan { float factor=1,farZ=0,fogStart=0,fogEnd=0; };
// Extend visibility, not FOV or geometry LOD. Keep a bounded common scale so
// the fog fade cannot move beyond the extended camera and reveal its hard edge.
inline Plan MakePlan(bool enabled,float requested,float nearZ,float farZ,float start,float end){
    Plan p{1,farZ,start,end};
    if(!enabled||!std::isfinite(requested)||requested<=1||requested>4)return p;
    if(!std::isfinite(nearZ)||!std::isfinite(farZ)||!std::isfinite(start)||!std::isfinite(end)||
       nearZ<=0||farZ<=nearZ||farZ>8000||start<0||end<=start||end>8000)return p;
    const float largest=farZ>end?farZ:end;
    p.factor=std::fmin(requested,8000.f/largest);
    p.farZ=farZ*p.factor;p.fogStart=start*p.factor;p.fogEnd=end*p.factor;
    return p;
}
}}
