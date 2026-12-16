#pragma once
#include "WeaponOptics.h"
#include "ScopeDepth.h"
#include <d3d9.h>

namespace CleanVR { namespace WeaponOptics {
inline Vec FittedOffset(Vec mount,const std::array<int,3>& mm){
 return {mount.x+.001f*mm[0],mount.y+.001f*mm[1],mount.z+.001f*mm[2]};
}
// Draw the same textured sight in the current eye, for a hand or a world gear instance.
inline bool DrawHousing(IDirect3DDevice9* dev,IDirect3DStateBlock9* state,const std::vector<IDirect3DTexture9*>& textures,
                        const Asset& asset,Vec shift,const Mat& drawn,const Mat& eye,const Mat& projection){
 if(FAILED(state->Capture()))return false;
 Mat location=Identity();SetPosition(location,shift);
 const Mat toEye=Mul(location,ScopeRelative(drawn,eye));
 const Mat identity=Identity();
 bool ok=true;auto check=[&](HRESULT hr){if(FAILED(hr))ok=false;};
 check(dev->SetVertexShader(nullptr));check(dev->SetPixelShader(nullptr));
 check(dev->SetFVF(D3DFVF_XYZ|D3DFVF_DIFFUSE|D3DFVF_TEX1));
 check(dev->SetStreamSourceFreq(0,1));
 check(dev->SetTransform(D3DTS_WORLD,(const D3DMATRIX*)&identity));
 check(dev->SetTransform(D3DTS_VIEW,(const D3DMATRIX*)&toEye));
 check(dev->SetTransform(D3DTS_PROJECTION,(const D3DMATRIX*)&projection));
 
 for(auto state:{D3DRS_ALPHATESTENABLE,D3DRS_LIGHTING,D3DRS_ALPHABLENDENABLE,D3DRS_FOGENABLE,
                D3DRS_VERTEXBLEND,D3DRS_INDEXEDVERTEXBLENDENABLE,D3DRS_CLIPPLANEENABLE})
  check(dev->SetRenderState(state,FALSE));
 check(dev->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE));
 check(dev->SetTextureStageState(0,D3DTSS_TEXCOORDINDEX,0));check(dev->SetTextureStageState(0,D3DTSS_TEXTURETRANSFORMFLAGS,D3DTTFF_DISABLE));
 check(dev->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_MODULATE));check(dev->SetTextureStageState(0,D3DTSS_COLORARG1,D3DTA_TEXTURE));
 check(dev->SetTextureStageState(0,D3DTSS_COLORARG2,D3DTA_DIFFUSE));check(dev->SetTextureStageState(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG1));
 check(dev->SetTextureStageState(0,D3DTSS_ALPHAARG1,D3DTA_DIFFUSE));check(dev->SetTextureStageState(1,D3DTSS_COLOROP,D3DTOP_DISABLE));
 check(dev->SetSamplerState(0,D3DSAMP_ADDRESSU,D3DTADDRESS_WRAP));check(dev->SetSamplerState(0,D3DSAMP_ADDRESSV,D3DTADDRESS_WRAP));
 for(const auto& part:asset.sections)
  if(ok&&!part.housing.empty()){
   if(part.texture<0||(unsigned)part.texture>=textures.size()||!textures[part.texture]){ok=false;break;}
   check(dev->SetTexture(0,textures[part.texture]));
   if(ok)check(dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST,(UINT)part.housing.size()/3,part.housing.data(),sizeof(WeaponOptics::Vertex)));
  }
 check(state->Apply());return ok;
}
}}
