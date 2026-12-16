#include "SniperMuzzleDraw.inl"
// One bounded presentation pass in each existing eye image. The native
// projectile and its trajectory are never changed. Native tracers keep
// their own mesh; only invisible rounds receive the existing small marker.
void DrawSniperBullet(){
    Engine::SniperAirView flight{};const bool airborne=Engine::SniperFlightView(flight);
    Mat muzzle{},muzzleEye{},muzzleProjection{};int artwork=0;float flashSeconds=0;
    const bool flash=Engine::SniperMuzzleView(muzzle,muzzleEye,muzzleProjection,artwork,flashSeconds);
    if(!airborne&&!flash)return;
    const Mat& eye=airborne?flight.eye:muzzleEye;const Mat& projection=airborne?flight.projection:muzzleProjection;
    if(!gunCrosshairState&&FAILED(device->CreateStateBlock(D3DSBT_ALL,&gunCrosshairState)))return;
    if(FAILED(gunCrosshairState->Capture()))return;
    IDirect3DSurface9 *previous=nullptr,*back=nullptr,*depth=nullptr;
    bool targetChanged=false,scene=false;
    bool ok=SUCCEEDED(device->GetRenderTarget(0,&previous))&&SUCCEEDED(device->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back));
    D3DSURFACE_DESC desc{},depthDesc{};if(ok)ok=SUCCEEDED(back->GetDesc(&desc));
    const HRESULT depthResult=device->GetDepthStencilSurface(&depth);
    ok=ok&&(SUCCEEDED(depthResult)||depthResult==D3DERR_NOTFOUND);
    const bool useDepth=depth&&SUCCEEDED(depth->GetDesc(&depthDesc))&&depthDesc.Width==desc.Width&&
        depthDesc.Height==desc.Height&&depthDesc.MultiSampleType==desc.MultiSampleType;
    if(ok){ok=SUCCEEDED(device->SetRenderTarget(0,back));targetChanged=ok;}
    if(ok)ok=SUCCEEDED(device->SetDepthStencilSurface(useDepth?depth:nullptr));
    if(ok){scene=SUCCEEDED(device->BeginScene());ok=scene;}
    if(ok){
        const Mat identity=Identity(),toEye=Mul(flight.bullet,Inverse(eye));
        D3DVIEWPORT9 vp{0,0,desc.Width,desc.Height,0,1};
        ok=SUCCEEDED(device->SetViewport(&vp))&&SetGunCrosshairState()&&
            SUCCEEDED(device->SetFVF(D3DFVF_XYZ|D3DFVF_DIFFUSE))&&
            SUCCEEDED(device->SetTransform(D3DTS_WORLD,reinterpret_cast<const D3DMATRIX*>(&identity)))&&
            SUCCEEDED(device->SetTransform(D3DTS_VIEW,reinterpret_cast<const D3DMATRIX*>(&identity)))&&
            SUCCEEDED(device->SetTransform(D3DTS_PROJECTION,reinterpret_cast<const D3DMATRIX*>(&projection)))&&
            SUCCEEDED(device->SetRenderState(D3DRS_ZENABLE,useDepth?D3DZB_TRUE:D3DZB_FALSE))&&
            SUCCEEDED(device->SetRenderState(D3DRS_ZFUNC,D3DCMP_LESSEQUAL))&&
            SUCCEEDED(device->SetRenderState(D3DRS_BLENDOP,D3DBLENDOP_ADD));
        struct Vertex{Vec p;DWORD color;};Vertex v[96];unsigned count=0;
        const auto triangle=[&](Vec a,Vec b,Vec c,DWORD color){
            v[count++]={Point(a,toEye),color};v[count++]={Point(b,toEye),color};v[count++]={Point(c,toEye),color};
        };
        for(unsigned i=0;airborne&&flight.marker&&i<8;++i){
            const float a=i*.7853981634f,b=(i+1)*.7853981634f;
            const Vec rearA{.004f*std::cos(a),.004f*std::sin(a),-.02f},rearB{.004f*std::cos(b),.004f*std::sin(b),-.02f};
            const Vec frontA{rearA.x,rearA.y,.008f},frontB{rearB.x,rearB.y,.008f};
            const DWORD shades[]={0xffc69a62,0xffe6bb7e,0xffb88950,0xff8c6036,0xff79502d,0xff9b703f,0xffd2a36b,0xffffd699};
            triangle(rearA,rearB,frontB,shades[i]);triangle(rearA,frontB,frontA,shades[i]);
            triangle(frontA,frontB,{0,0,.024f},shades[i]);triangle(rearB,rearA,{0,0,-.02f},0xffb69568);
        }
        if(ok&&count)device->DrawPrimitiveUP(D3DPT_TRIANGLELIST,count/3,v,sizeof(Vertex));
        const float length=SniperAir::VisibleLength(flight.travelled);
        if(ok&&airborne&&length>.01f){
            // Two faint ribbons form a short curling wake behind the same
            // smoothed bullet position used by both camera presets.
            Vertex trail[SniperAir::TrailSegments*12];unsigned n=0;
            const Mat fromEye=Inverse(toEye);
            const Vec eyeRight=Direction({1,0,0},fromEye);
            for(unsigned strand=0;strand<2;++strand)for(unsigned i=0;i<SniperAir::TrailSegments;++i){
                Vec p[2][2];DWORD color[2];
                for(unsigned j=0;j<2;++j){
                    const float t=float(i+j)/SniperAir::TrailSegments;
                    const Vec center=SniperAir::TrailPoint(strand,t,flight.seconds,length);
                    const Vec width=Scale(eyeRight,.0025f+.002f*t);
                    p[j][0]=Point(Sub(center,width),toEye);p[j][1]=Point(Add(center,width),toEye);
                    color[j]=0x00bedae5|(DWORD(255.f*SniperAir::TrailAlpha(t))<<24);
                }
                for(auto index:{0u,2u,3u,0u,3u,1u})trail[n++]={p[index/2][index%2],color[index/2]};
            }
            const bool blend=SUCCEEDED(device->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE))&&
                SUCCEEDED(device->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA))&&
                SUCCEEDED(device->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA));
            if(blend)device->DrawPrimitiveUP(D3DPT_TRIANGLELIST,n/3,trail,sizeof(Vertex));
        }
        if(ok&&flash)DrawSniperMuzzle(muzzle,muzzleEye,artwork,flashSeconds);
    }
    if(scene)device->EndScene();
    if(targetChanged){device->SetRenderTarget(0,previous);device->SetDepthStencilSurface(depth);}
    if(FAILED(gunCrosshairState->Apply()))ReportRenderFailure("sniper bullet state restore",E_FAIL);
    Release(depth);Release(back);Release(previous);
}
