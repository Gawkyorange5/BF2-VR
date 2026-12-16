// A head-centered surround only. Native aiming/status remains on its existing
// gun-relative HUD. No camera/weapon/turret transform is changed or written.
#include "MountedSightArtwork.inl"
IDirect3DTexture9* mountedSightTexture=nullptr;
IDirect3DStateBlock9* mountedSightState=nullptr;
unsigned mountedSightId=0;bool mountedSightBlocked=false;
void ResetMountedSight(){
    Release(mountedSightState);Release(mountedSightTexture);mountedSightId=0;mountedSightBlocked=false;
    Engine::MountedSightReady(false);
}
void PrepareMountedSight(){
    const unsigned id=Engine::MountedSightArtwork();
    if(!id||id>=sizeof(mountedSightBytes)/sizeof(mountedSightBytes[0])||mountedSightBlocked)return;
    if(id!=mountedSightId){Release(mountedSightTexture);mountedSightId=0;}
    HRESULT hr=S_OK;
    if(!mountedSightTexture){const auto& art=mountedSightBytes[id];
        hr=D3DXCreateTextureFromFileInMemoryEx(device,art.data,art.size,D3DX_DEFAULT_NONPOW2,D3DX_DEFAULT_NONPOW2,
            1,0,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,D3DX_FILTER_NONE,D3DX_FILTER_NONE,0,nullptr,nullptr,&mountedSightTexture);
        if(SUCCEEDED(hr))mountedSightId=id;
    }
    if(SUCCEEDED(hr)&&!mountedSightState)hr=device->CreateStateBlock(D3DSBT_ALL,&mountedSightState);
    if(FAILED(hr)){mountedSightBlocked=true;Log("SIGHT194 surround unavailable hr=%08X; native model retained",unsigned(hr));return;}
    Engine::MountedSightReady(true);
}
bool DrawMountedSight(){
    Mat projection{};if(!mountedSightTexture||!Engine::MountedSightProjection(projection))return true;
    if(!std::isfinite(projection.m[0][0]+projection.m[1][1])||projection.m[0][0]<=.1f||projection.m[1][1]<=.1f)return false;
    HRESULT hr=mountedSightState->Capture();if(FAILED(hr))return false;
    IDirect3DSurface9 *previous=nullptr,*back=nullptr,*depth=nullptr;
    const auto check=[&](HRESULT r){if(FAILED(r)&&SUCCEEDED(hr))hr=r;};
    check(device->GetRenderTarget(0,&previous));check(device->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back));
    if(SUCCEEDED(hr)){const auto r=device->GetDepthStencilSurface(&depth);if(r!=D3DERR_NOTFOUND)check(r);}
    D3DSURFACE_DESC desc{};if(SUCCEEDED(hr))check(back->GetDesc(&desc));
    bool changed=false,began=false;
    if(SUCCEEDED(hr)){check(device->SetRenderTarget(0,back));changed=SUCCEEDED(hr);}
    if(SUCCEEDED(hr))check(device->SetDepthStencilSurface(nullptr));
    if(SUCCEEDED(hr)){check(device->BeginScene());began=SUCCEEDED(hr);}
    if(began){
        check(device->SetVertexShader(nullptr));check(device->SetPixelShader(nullptr));
        check(device->SetFVF(D3DFVF_XYZRHW|D3DFVF_TEX1));check(device->SetStreamSourceFreq(0,1));
        check(device->SetTexture(0,mountedSightTexture));
        for(auto state:{D3DRS_ZENABLE,D3DRS_ZWRITEENABLE,D3DRS_FOGENABLE,D3DRS_LIGHTING,D3DRS_ALPHATESTENABLE,
            D3DRS_SCISSORTESTENABLE,D3DRS_STENCILENABLE,D3DRS_SRGBWRITEENABLE,D3DRS_SEPARATEALPHABLENDENABLE})check(device->SetRenderState(state,FALSE));
        check(device->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE));
        check(device->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA));check(device->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA));
        check(device->SetRenderState(D3DRS_BLENDOP,D3DBLENDOP_ADD));check(device->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE));
        check(device->SetRenderState(D3DRS_FILLMODE,D3DFILL_SOLID));check(device->SetRenderState(D3DRS_COLORWRITEENABLE,15));
        check(device->SetRenderState(D3DRS_CLIPPLANEENABLE,0));check(device->SetRenderState(D3DRS_MULTISAMPLEMASK,0xffffffff));
        check(device->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1));check(device->SetTextureStageState(0,D3DTSS_COLORARG1,D3DTA_TEXTURE));
        check(device->SetTextureStageState(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG1));check(device->SetTextureStageState(0,D3DTSS_ALPHAARG1,D3DTA_TEXTURE));
        check(device->SetTextureStageState(0,D3DTSS_TEXCOORDINDEX,0));check(device->SetTextureStageState(0,D3DTSS_TEXTURETRANSFORMFLAGS,D3DTTFF_DISABLE));
        check(device->SetTextureStageState(1,D3DTSS_COLOROP,D3DTOP_DISABLE));
        check(device->SetSamplerState(0,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP));check(device->SetSamplerState(0,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP));
        check(device->SetSamplerState(0,D3DSAMP_MINFILTER,D3DTEXF_LINEAR));check(device->SetSamplerState(0,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR));
        check(device->SetSamplerState(0,D3DSAMP_MIPFILTER,D3DTEXF_NONE));check(device->SetSamplerState(0,D3DSAMP_SRGBTEXTURE,FALSE));
        D3DVIEWPORT9 viewport{0,0,desc.Width,desc.Height,0,1};check(device->SetViewport(&viewport));
        // Angular coordinates, not a world-space quad. Each asymmetric eye
        // sees the same head-centered aperture; clamped black edges are opaque
        // for the entire eye, at every head/turret angle and HUD depth setting.
        const float left=.5f+(-1-projection.m[2][0])/projection.m[0][0]/3.1f;
        const float right=.5f+(1-projection.m[2][0])/projection.m[0][0]/3.1f;
        const float top=.5f-(1-projection.m[2][1])/projection.m[1][1]/2.1f;
        const float bottom=.5f-(-1-projection.m[2][1])/projection.m[1][1]/2.1f;
        struct Vertex{float x,y,z,w,u,v;};const float width=float(desc.Width)-.5f,height=float(desc.Height)-.5f;
        const Vertex vertices[]={{-.5f,-.5f,0,1,left,top},{width,-.5f,0,1,right,top},{-.5f,height,0,1,left,bottom},{width,height,0,1,right,bottom}};
        if(SUCCEEDED(hr))check(device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,vertices,sizeof(Vertex)));
        check(device->EndScene());
    }
    if(changed){check(device->SetRenderTarget(0,previous));check(device->SetDepthStencilSurface(depth));}
    check(mountedSightState->Apply());Release(previous);Release(back);Release(depth);
    if(FAILED(hr)){mountedSightBlocked=true;Log("SIGHT194 surround draw failed hr=%08X; native model restored next pair",unsigned(hr));return false;}
    static unsigned reports=0;if(reports++<8)Log("SIGHT194 head-centered surround drawn art=%u size=%ux%u; native material intercepted this eye",mountedSightId,desc.Width,desc.Height);
    return true;
}
