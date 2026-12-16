#include "NativeOpticArtwork.inl"
// D3DX checks Ex pool support before our managed-resource bridge. DEFAULT
// uses its supported staging upload on both classic D3D9 and native D3D9Ex.
// BF2 is a 32-bit process. Visiting every kit must not retain a texture per
// weapon indefinitely. Four recently used sights bound the GPU cache.
struct NativeOpticCacheEntry {int id=0;unsigned long long used=0;IDirect3DTexture9* texture=nullptr;};
NativeOpticCacheEntry nativeOpticCache[4]{};
unsigned long long nativeOpticUse=0;
ULONGLONG nativeOpticRetryAfter[sizeof(nativeOpticBytes)/sizeof(nativeOpticBytes[0])]{};
IDirect3DTexture9* NativeOpticTexture(int id){
    if(id<=0||id>=int(sizeof(nativeOpticBytes)/sizeof(nativeOpticBytes[0])))return nullptr;
    for(auto& entry:nativeOpticCache)if(entry.id==id&&entry.texture){entry.used=++nativeOpticUse;return entry.texture;}
    if(GetTickCount64()<nativeOpticRetryAfter[id])return nullptr;
    NativeOpticCacheEntry* entry=&nativeOpticCache[0];
    for(auto& candidate:nativeOpticCache)if(candidate.used<entry->used)entry=&candidate;
    Release(entry->texture);entry->id=id;entry->used=++nativeOpticUse;
    {
        const auto& art=nativeOpticBytes[id];
        const HRESULT hr=D3DXCreateTextureFromFileInMemoryEx(device,art.data,art.size,
            D3DX_DEFAULT_NONPOW2,D3DX_DEFAULT_NONPOW2,1,0,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,
            D3DX_FILTER_NONE,D3DX_FILTER_NONE,0,nullptr,nullptr,&entry->texture);
        nativeOpticRetryAfter[id]=entry->texture?0:GetTickCount64()+5000;
        Log("OPTIC187 original weapon reticle=%d ready=%d hr=%08X",id,!!entry->texture,unsigned(hr));
    }
    return entry->texture;
}
void ResetNativeOpticArtwork(){
    for(auto& entry:nativeOpticCache){Release(entry.texture);entry={};}
    for(auto& retry:nativeOpticRetryAfter)retry=0;
    nativeOpticUse=0;
}
