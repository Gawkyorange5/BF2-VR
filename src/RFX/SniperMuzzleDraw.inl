#include "NativeMuzzleArtwork.inl"
IDirect3DTexture9* sniperMuzzleTexture=nullptr;
int sniperMuzzleTextureId=0;ULONGLONG sniperMuzzleRetry=0;
void ResetSniperBulletVisuals(){Release(sniperMuzzleTexture);sniperMuzzleTextureId=0;sniperMuzzleRetry=0;}
IDirect3DTexture9* SniperMuzzleTexture(int id){
    if(id<=0||id>=int(sizeof(nativeMuzzleArt)/sizeof(nativeMuzzleArt[0])))return nullptr;
    const auto& art=nativeMuzzleArt[id];if(!art.bytes||!art.size)return nullptr;
    if(id!=sniperMuzzleTextureId){ResetSniperBulletVisuals();sniperMuzzleTextureId=id;}
    if(sniperMuzzleTexture||GetTickCount64()<sniperMuzzleRetry)return sniperMuzzleTexture;
    const HRESULT hr=D3DXCreateTextureFromFileInMemoryEx(device,art.bytes,art.size,D3DX_DEFAULT_NONPOW2,D3DX_DEFAULT_NONPOW2,
        1,0,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,D3DX_FILTER_NONE,D3DX_FILTER_NONE,0,nullptr,nullptr,&sniperMuzzleTexture);
    sniperMuzzleRetry=sniperMuzzleTexture?0:GetTickCount64()+5000;
    Log("SNIPER190 native muzzle artwork=%d ready=%d hr=%08X",id,!!sniperMuzzleTexture,unsigned(hr));
    return sniperMuzzleTexture;
}
void DrawSniperMuzzle(const Mat& muzzle,const Mat& eye,int artwork,float seconds){
    auto* texture=SniperMuzzleTexture(artwork);if(!texture)return;
    const auto& art=nativeMuzzleArt[artwork];const float fade=SniperAir::FlashOpacity(seconds);if(fade<=0)return;
    struct Vertex{Vec p;DWORD color;float u,v;};Vertex v[384];unsigned count=0;
    const DWORD color=(art.color&0xffffff)|(DWORD(255.f*fade)<<24);
    Mat local=muzzle;
    if(art.billboard){local=eye;SetPosition(local,Position(muzzle));}
    const Mat toEye=Mul(local,Inverse(eye));
    if(art.billboard){
        const float r=art.scale*.5f;
        const Vec p[6]={{-r,-r,0},{-r,r,0},{r,r,0},{-r,-r,0},{r,r,0},{r,-r,0}};
        const float uv[6][2]={{0,1},{0,0},{1,0},{0,1},{1,0},{1,1}};
        for(unsigned i=0;i<6;++i)v[count++]={Point(p[i],toEye),color,uv[i][0],uv[i][1]};
    }else{
        if(!art.vertices||!art.count||art.count>384||art.count%3)return;
        for(unsigned i=0;i<art.count;++i){const auto& a=art.vertices[i];v[count++]={Point(Scale(a.p,art.scale),toEye),color,a.u,a.v};}
    }
    const bool ok=SUCCEEDED(device->SetFVF(D3DFVF_XYZ|D3DFVF_DIFFUSE|D3DFVF_TEX1))&&
        SUCCEEDED(device->SetTexture(0,texture))&&
        SUCCEEDED(device->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE))&&
        SUCCEEDED(device->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA))&&
        SUCCEEDED(device->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_ONE))&&
        SUCCEEDED(device->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_MODULATE))&&
        SUCCEEDED(device->SetTextureStageState(0,D3DTSS_COLORARG1,D3DTA_TEXTURE))&&
        SUCCEEDED(device->SetTextureStageState(0,D3DTSS_COLORARG2,D3DTA_DIFFUSE))&&
        SUCCEEDED(device->SetTextureStageState(0,D3DTSS_ALPHAOP,D3DTOP_MODULATE))&&
        SUCCEEDED(device->SetTextureStageState(0,D3DTSS_ALPHAARG1,D3DTA_TEXTURE))&&
        SUCCEEDED(device->SetTextureStageState(0,D3DTSS_ALPHAARG2,D3DTA_DIFFUSE))&&
        SUCCEEDED(device->SetTextureStageState(0,D3DTSS_TEXCOORDINDEX,0))&&
        SUCCEEDED(device->SetSamplerState(0,D3DSAMP_MINFILTER,D3DTEXF_LINEAR))&&
        SUCCEEDED(device->SetSamplerState(0,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR))&&
        SUCCEEDED(device->SetSamplerState(0,D3DSAMP_MIPFILTER,D3DTEXF_NONE))&&
        SUCCEEDED(device->SetSamplerState(0,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP))&&
        SUCCEEDED(device->SetSamplerState(0,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP))&&
        SUCCEEDED(device->SetSamplerState(0,D3DSAMP_SRGBTEXTURE,FALSE));
    if(ok)device->DrawPrimitiveUP(D3DPT_TRIANGLELIST,count/3,v,sizeof(Vertex));
}
