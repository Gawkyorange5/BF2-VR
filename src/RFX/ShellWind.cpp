#include <Windows.h>
#include <xaudio2.h>
#include <cmath>
#include <algorithm>
#include "ShellWind.h"
#include "VrSettings.h"
#pragma comment(lib,"ole32.lib")

namespace CleanVR { namespace ShellWind { namespace {
IXAudio2* engine=nullptr;IXAudio2MasteringVoice* master=nullptr;IXAudio2SourceVoice* voice=nullptr;
SRWLOCK lock=SRWLOCK_INIT;bool attempted=false;volatile LONG available=0;
constexpr unsigned samples=2400;short pcm[3][samples]{};unsigned next=0,seed=0x177BF2;
float low=0,slow=0,gain=0;double phase=0;
struct Events final:IXAudio2EngineCallback {
    void STDMETHODCALLTYPE OnProcessingPassStart() override {}
    void STDMETHODCALLTYPE OnProcessingPassEnd() override {}
    void STDMETHODCALLTYPE OnCriticalError(HRESULT) override {InterlockedExchange(&available,0);}
} events;
bool Initialize(){
    if(attempted)return InterlockedCompareExchange(&available,0,0)!=0;attempted=true;
    HMODULE module=LoadLibraryExW(L"xaudio2_9.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);if(!module)return false;
    using Create=HRESULT(WINAPI*)(IXAudio2**,UINT32,XAUDIO2_PROCESSOR);
    const auto create=reinterpret_cast<Create>(GetProcAddress(module,"XAudio2Create"));if(!create)return false;
    const HRESULT com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    HRESULT hr=create(&engine,0,XAUDIO2_DEFAULT_PROCESSOR);
    if(SUCCEEDED(hr))hr=engine->RegisterForCallbacks(&events);
    if(SUCCEEDED(hr))hr=engine->CreateMasteringVoice(&master,2,48000,0,nullptr,nullptr,AudioCategory_GameEffects);
    WAVEFORMATEX format{};format.wFormatTag=WAVE_FORMAT_PCM;format.nChannels=1;format.nSamplesPerSec=48000;
    format.wBitsPerSample=16;format.nBlockAlign=2;format.nAvgBytesPerSec=96000;
    if(SUCCEEDED(hr))hr=engine->CreateSourceVoice(&voice,&format,0,1.f);
    if(SUCCEEDED(hr))hr=voice->Start();
    if(SUCCEEDED(com))CoUninitialize();
    if(FAILED(hr)){
        if(voice){voice->DestroyVoice();voice=nullptr;}if(master){master->DestroyVoice();master=nullptr;}
        if(engine){engine->UnregisterForCallbacks(&events);engine->Release();engine=nullptr;}
        Log("SHELL177 wind audio unavailable hr=%08X",hr);return false;
    }
    InterlockedExchange(&available,1);Log("SHELL177 procedural wind ready; finite 50ms buffers; no game audio replacement");return true;
}
}
void Stop(){
    AcquireSRWLockExclusive(&lock);
    if(voice){voice->Stop();voice->FlushSourceBuffers();}
    gain=low=slow=0;ReleaseSRWLockExclusive(&lock);
}
void Update(float intensity){
    if(!std::isfinite(intensity)||intensity<0)intensity=0;if(intensity>1)intensity=1;
    AcquireSRWLockExclusive(&lock);
    if(intensity>0&&!Initialize()){ReleaseSRWLockExclusive(&lock);return;}
    if(!voice||!InterlockedCompareExchange(&available,0,0)){ReleaseSRWLockExclusive(&lock);return;}
    XAUDIO2_VOICE_STATE state{};voice->GetState(&state,XAUDIO2_VOICE_NOSAMPLESPLAYED);
    if(intensity==0&&gain<.001f){ReleaseSRWLockExclusive(&lock);return;}
    voice->Start();
    // At most 100ms queued. Three backing slots cannot be overwritten while
    // either of the two queued buffers is still owned by XAudio2.
    while(state.BuffersQueued<2){
        for(unsigned i=0;i<samples;++i){
            seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;
            const float noise=float(seed&65535)/32767.5f-1.f;
            low+=(noise-low)*.14f;slow+=(low-slow)*.006f;
            gain+=(intensity-gain)*.0015f;phase+=.00023;
            const float envelope=float(.82+.18*std::sin(phase));
            // Edge taper bounds clicks if updates stall and a queue expires.
            const float edge=std::min(1.f,std::min(float(i),float(samples-1-i))/96.f);
            float value=(low-slow)*gain*envelope*edge*.70f;
            value=std::max(-.35f,std::min(.35f,value));pcm[next][i]=short(value*32767.f);
        }
        XAUDIO2_BUFFER b{};b.AudioBytes=sizeof(pcm[next]);b.pAudioData=reinterpret_cast<const BYTE*>(pcm[next]);
        if(FAILED(voice->SubmitSourceBuffer(&b))){InterlockedExchange(&available,0);break;}
        next=(next+1)%3;++state.BuffersQueued;
    }
    ReleaseSRWLockExclusive(&lock);
}
}}
