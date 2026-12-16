// Adapted from BF2142VR c2c254d (MIT); see licenses/BF2142VR-MIT.txt.
#include "LegacyShaderMemory.h"
#include <cstdint>
#include <cstring>
#include <algorithm>

namespace CleanVR { namespace LegacyShaderMemory {
namespace {
constexpr size_t granule=64*1024, capacity=64*1024*1024, slots=capacity/granule;
BYTE* arena=nullptr;
// 0 free, block length at start, 0xffff continuation. No heap allocation in hooks.
unsigned short blocks[slots]{};
SRWLOCK lock=SRWLOCK_INIT;
size_t active=0, peak=0, allocations=0, failures=0;
volatile LONG heapFailures=0;
HMODULE installed=nullptr;
HANDLE shaderHeap=nullptr;uintptr_t heapBegin=0,heapEnd=0;
constexpr size_t heapCapacity=128*1024*1024;
// Special Forces can exhaust one 128 MiB effect heap while loading a map.
// Keep the original reservation and add low-address heaps only when required.
// Published entries never move or disappear during this process.
struct ExtraHeap { HANDLE handle; uintptr_t begin,end; };
constexpr LONG maxExtraHeaps=63;
constexpr size_t maxHeapReserved=1024*1024*1024;
ExtraHeap extraHeaps[maxExtraHeaps]{};
volatile LONG extraHeapCount=0;
size_t extraHeapReserved=0;
SRWLOCK heapGrowthLock=SRWLOCK_INIT;
ShaderMemoryLog memoryLog=nullptr;
using CreateHeapAt=HANDLE(NTAPI*)(ULONG,void*,SIZE_T,SIZE_T,void*,void*);
CreateHeapAt createHeapAt=nullptr;
DWORD heapPlacementError=0;
size_t heapLargestFree=0;
using Malloc=void*(__cdecl*)(size_t);using CrtFree=void(__cdecl*)(void*);
using Size=size_t(__cdecl*)(void*);
CrtFree crtFree=nullptr;Size crtSize=nullptr;
HANDLE HeapOwner(void* p){
    const auto a=reinterpret_cast<uintptr_t>(p);
    if(a>=heapBegin && a<heapEnd)return shaderHeap;
    const LONG count=InterlockedCompareExchange(&extraHeapCount,0,0);
    for(LONG i=0;i<count;++i)if(a>=extraHeaps[i].begin && a<extraHeaps[i].end)return extraHeaps[i].handle;
    return nullptr;
}
bool OwnsHeap(void* p){return HeapOwner(p)!=nullptr;}
bool CreateLowHeap(ExtraHeap& result,size_t requested=heapCapacity,bool smaller=false){
    // HeapCreate has no address argument. On a populated LAA process it can
    // choose >2 GiB repeatedly even when smaller low holes are available.
    // Reserve a verified free low range explicitly, then use the native
    // serialized, NON-growable heap over that caller-owned reservation.
    // RtlCreateHeap's HeapBase contract is documented by Microsoft; flags=0
    // prevents a later allocation escaping into an unverified high segment.
    heapPlacementError=0;heapLargestFree=0;
    if(!createHeapAt){heapPlacementError=ERROR_PROC_NOT_FOUND;return false;}
    for(size_t bytes=requested;bytes>=4*1024*1024;bytes/=2){
        uintptr_t candidate=0;
        for(uintptr_t cursor=granule;cursor<0x80000000;){
            MEMORY_BASIC_INFORMATION info{};
            if(!VirtualQuery(reinterpret_cast<void*>(cursor),&info,sizeof(info))){heapPlacementError=GetLastError();break;}
            const uintptr_t base=reinterpret_cast<uintptr_t>(info.BaseAddress);
            const uintptr_t end=base+(std::min)(size_t(0x80000000-base),size_t(info.RegionSize));
            if(end<=cursor)break;
            if(info.State==MEM_FREE){
                const uintptr_t aligned=(base+granule-1)&~(granule-1);
                const size_t available=end>aligned?end-aligned:0;
                heapLargestFree=(std::max)(heapLargestFree,available);
                if(available>=bytes){
                    // Highest suitable range preserves lower holes for native
                    // game allocations. VirtualAlloc validates the race with
                    // other allocation threads; it never replaces a mapping.
                    candidate=(end-bytes)&~(granule-1);
                }
            }
            cursor=end;
        }
        if(candidate){
            void* reservation=VirtualAlloc(reinterpret_cast<void*>(candidate),bytes,MEM_RESERVE,PAGE_READWRITE);
            if(reservation){
                HANDLE heap=createHeapAt(0,reservation,bytes,1024*1024,nullptr,nullptr);
                if(heap){
                    const uintptr_t h=reinterpret_cast<uintptr_t>(heap);
                    if(h>=candidate && h<candidate+bytes){result={heap,candidate,candidate+bytes};return true;}
                    HeapDestroy(heap);
                    heapPlacementError=ERROR_INVALID_ADDRESS;
                }else heapPlacementError=GetLastError();
                // Caller-supplied reservations stay caller-owned on failure
                // and on HeapDestroy. Verified in the native fixture.
                VirtualFree(reservation,0,MEM_RELEASE);
            }else heapPlacementError=GetLastError();
        }
        if(!smaller)break;
    }
    if(!heapPlacementError)heapPlacementError=ERROR_NOT_ENOUGH_MEMORY;
    return false;
}
void* TryExistingHeaps(size_t bytes,LONG count){
    // Prefer the newest heap after growth. Freed space in earlier heaps is
    // still reusable; there is no large upfront increase in reservation.
    for(LONG i=count;i>0;--i)if(void* p=HeapAlloc(extraHeaps[i-1].handle,0,bytes))return p;
    return HeapAlloc(shaderHeap,0,bytes);
}
void* AllocateSmall(size_t bytes){
    LONG count=InterlockedCompareExchange(&extraHeapCount,0,0);
    if(void* p=TryExistingHeaps(bytes,count))return p;
    AcquireSRWLockExclusive(&heapGrowthLock);
    count=InterlockedCompareExchange(&extraHeapCount,0,0);
    // Another thread may have grown the pool or released space meanwhile.
    void* p=TryExistingHeaps(bytes,count);
    bool grew=false;ExtraHeap added{};size_t reserved=heapCapacity+extraHeapReserved;
    const size_t remaining=maxHeapReserved-reserved;
    size_t request=heapCapacity;while(request>remaining)request/=2;
    if(!p && count<maxExtraHeaps && request>=4*1024*1024 && CreateLowHeap(added,request,true)){
        p=HeapAlloc(added.handle,0,bytes);
        if(p){
            extraHeaps[count]=added;
            extraHeapReserved+=added.end-added.begin;reserved=heapCapacity+extraHeapReserved;
            InterlockedExchange(&extraHeapCount,count+1);
            grew=true;
        }else {heapPlacementError=GetLastError();HeapDestroy(added.handle);VirtualFree(reinterpret_cast<void*>(added.begin),0,MEM_RELEASE);}
    }
    const DWORD placementError=heapPlacementError;const size_t largestFree=heapLargestFree;
    ReleaseSRWLockExclusive(&heapGrowthLock);
    if(grew && memoryLog)memoryLog("SHADER160 effect heap expanded: heaps=%ld reservedMiB=%zu addedMiB=%zu base=%p; explicitly below 2 GiB; committed on demand.",count+2,reserved/(1024*1024),(added.end-added.begin)/(1024*1024),added.handle);
    if(!p){
        const LONG failed=InterlockedIncrement(&heapFailures);
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        if(failed<=3 && memoryLog)memoryLog("SHADER160 allocation failed: bytes=%zu heaps=%ld failures=%ld reserveMiB=%zu largestLowFreeMiB=%zu placementError=%lu; no high-address fallback.",bytes,InterlockedCompareExchange(&extraHeapCount,0,0)+1,failed,reserved/(1024*1024),largestFree/(1024*1024),placementError);
    }
    return p;
}

using Alloc=LPVOID(WINAPI*)(LPVOID,SIZE_T,DWORD,DWORD);
using Free=BOOL(WINAPI*)(LPVOID,SIZE_T,DWORD);
Alloc originalAlloc=VirtualAlloc; Free originalFree=VirtualFree;
bool Owns(const void* p) {
    const auto a=reinterpret_cast<uintptr_t>(p), b=reinterpret_cast<uintptr_t>(arena);
    return arena && a>=b && a-b<capacity;
}
void* WINAPI Allocate(void* address,SIZE_T size,DWORD flags,DWORD protect) {
    // Explicit commits to our reservation retain ordinary page semantics.
    if(address || !(flags&(MEM_RESERVE|MEM_COMMIT)) ||
        (flags&~(MEM_RESERVE|MEM_COMMIT|MEM_TOP_DOWN)))
        return originalAlloc(address,size,flags,protect);
    if(!size || size>capacity) { SetLastError(ERROR_NOT_ENOUGH_MEMORY); return nullptr; }
    const size_t needed=(size+granule-1)/granule;
    AcquireSRWLockExclusive(&lock);
    size_t run=0,start=0;
    for(size_t i=0;i<slots;++i) {
        if(blocks[i]) {run=0;continue;}
        if(!run)start=i;
        if(++run!=needed)continue;
        BYTE* result=arena+start*granule;
        if((flags&MEM_COMMIT) && !originalAlloc(result,size,MEM_COMMIT,protect))break;
        blocks[start]=static_cast<unsigned short>(needed);
        for(size_t j=1;j<needed;++j)blocks[start+j]=0xffff;
        active+=needed*granule;peak=(std::max)(peak,active);++allocations;
        ReleaseSRWLockExclusive(&lock);return result;
    }
    ++failures;ReleaseSRWLockExclusive(&lock);
    SetLastError(ERROR_NOT_ENOUGH_MEMORY);return nullptr;
}
BOOL WINAPI Release(void* address,SIZE_T size,DWORD flags) {
    if(!Owns(address))return originalFree(address,size,flags);
    const size_t offset=static_cast<BYTE*>(address)-arena;
    AcquireSRWLockExclusive(&lock);
    size_t index=offset/granule;
    while(index && blocks[index]==0xffff)--index;
    const size_t count=blocks[index],start=index*granule,end=start+count*granule;
    BOOL ok=FALSE;
    if(!count || count==0xffff || (flags!=MEM_RELEASE && flags!=MEM_DECOMMIT)) {
        SetLastError(ERROR_INVALID_ADDRESS);
    } else if(flags==MEM_DECOMMIT) {
        // Zero-size decommit means this logical reservation, never the entire
        // backing arena (which may contain another live shader's pages).
        if(!size && offset==start)size=count*granule;
        if(size && size<=end-offset)ok=originalFree(address,size,MEM_DECOMMIT);
        else SetLastError(ERROR_INVALID_PARAMETER);
    } else if(size || offset!=start) {
        SetLastError(ERROR_INVALID_PARAMETER);
    } else {
        ok=originalFree(address,count*granule,MEM_DECOMMIT);
        if(ok){for(size_t j=0;j<count;++j)blocks[index+j]=0;active-=count*granule;}
    }
    ReleaseSRWLockExclusive(&lock);return ok;
}
void* __cdecl LowMalloc(size_t bytes) {
    if(bytes<0x70000){
        return AllocateSmall(bytes?bytes:1);
    }
    // Fixed Win32 heaps cannot allocate individual blocks >= 512 KiB.
    // Large D3DX buffers use our page arena with a size header.
    if(bytes>capacity-16){SetLastError(ERROR_NOT_ENOUGH_MEMORY);return nullptr;}
    auto* p=static_cast<BYTE*>(Allocate(nullptr,bytes+16,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
    if(p){std::memcpy(p,&bytes,sizeof(bytes));return p+16;}return nullptr;
}
void __cdecl LowFree(void* p) {
    if(!p)return;
    if(HANDLE owner=HeapOwner(p)){HeapFree(owner,0,p);return;}
    if(Owns(p)){Release(static_cast<BYTE*>(p)-16,0,MEM_RELEASE);return;}
    crtFree(p); // Objects allocated before installation keep their original owner.
}
void* __cdecl LowCalloc(size_t count,size_t bytes) {
    if(bytes && count>SIZE_MAX/bytes)return nullptr;
    size_t size=count*bytes;auto* p=LowMalloc(size);if(p)std::memset(p,0,size);return p;
}
void* __cdecl LowRealloc(void* p,size_t bytes) {
    if(!p)return LowMalloc(bytes);
    if(!bytes){LowFree(p);return nullptr;}
    size_t oldSize=0;
    if(HANDLE owner=HeapOwner(p))oldSize=HeapSize(owner,0,p);
    else if(Owns(p))std::memcpy(&oldSize,static_cast<BYTE*>(p)-16,sizeof(oldSize));
    else oldSize=crtSize(p);
    if(oldSize==SIZE_MAX)return nullptr;
    auto* result=LowMalloc(bytes);if(result){std::memcpy(result,p,(std::min)(bytes,oldSize));LowFree(p);}return result;
}
char* __cdecl LowStrdup(const char* p) {
    if(!p)return nullptr;size_t size=std::strlen(p)+1;
    auto* result=static_cast<char*>(LowMalloc(size));if(result)std::memcpy(result,p,size);return result;
}
void* WINAPI LowHeapAlloc(HANDLE heap,DWORD flags,SIZE_T bytes) {
    if(heap!=GetProcessHeap() || flags&~HEAP_ZERO_MEMORY)return HeapAlloc(heap,flags,bytes);
    void* p=LowMalloc(bytes);if(p && (flags&HEAP_ZERO_MEMORY))std::memset(p,0,bytes);return p;
}
BOOL WINAPI LowHeapFree(HANDLE heap,DWORD flags,void* p) {
    if(OwnsHeap(p) || Owns(p)){LowFree(p);return TRUE;}return HeapFree(heap,flags,p);
}
bool Profile(BYTE* image) {
    __try {
        auto* dos=reinterpret_cast<IMAGE_DOS_HEADER*>(image);
        if(dos->e_magic!=IMAGE_DOS_SIGNATURE || dos->e_lfanew<0 || dos->e_lfanew>4096)return false;
        auto* pe=reinterpret_cast<IMAGE_NT_HEADERS*>(image+dos->e_lfanew);
        if(pe->Signature!=IMAGE_NT_SIGNATURE || pe->FileHeader.Machine!=IMAGE_FILE_MACHINE_I386 ||
           pe->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR32_MAGIC ||
           pe->FileHeader.TimeDateStamp!=0x423b781a ||
           pe->OptionalHeader.SizeOfImage!=0x253000)return false;
        // BF2 d3dx9_25.dll: independently inspected, NOT d3dx9_29 offsets.
        // File SHA256: 4c54df27ce84d21b2924e64ff79b13e7876ce85d8e0c9c1d0abd8da73888187a.
        // Verify the tagged-pointer decode, reserve/commit instruction sequences,
        // and relocated IAT operands before touching this runtime's imports.
        const BYTE tag[]={0xf7,0xd0,0x80,0x78,0x14,0x03,0x75,0x38,0x8b,0x50,0x18};
        const BYTE reserve[]={0x68,0x00,0x20,0x00,0x00,0xff,0x75,0x0c,0x6a,0x00,0xff,0x15};
        const BYTE commit[]={0x85,0xc0,0x75,0x11,0x68,0x00,0x80,0x00,0x00,0x50,0xff,0x75,0xfc,0xff,0x15};
        DWORD allocOperand=0,freeOperand=0;
        std::memcpy(&allocOperand,image+0x20ad9d,4);
        std::memcpy(&freeOperand,image+0x20add8,4);
        return !std::memcmp(image+0x10bcf3,tag,sizeof(tag)) &&
            !std::memcmp(image+0x20ad91,reserve,sizeof(reserve)) &&
            !std::memcmp(image+0x20adc9,commit,sizeof(commit)) &&
            allocOperand==reinterpret_cast<DWORD>(image+0x10f8) &&
            freeOperand==reinterpret_cast<DWORD>(image+0x10fc);
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
}
bool HasExternalGuard(HMODULE original,HMODULE expected) {
    auto* image=reinterpret_cast<BYTE*>(original);
    if(!original||!expected||original==expected||!Profile(image))return false;
    const unsigned imports[]={0x10f8,0x10fc,0x1160,0x1168,0x1240,0x1244,0x1248,0x1254,0x1258,0x12a4,0x12a8};
    for(unsigned offset:imports){
        const void* address=*reinterpret_cast<void**>(image+offset);HMODULE owner=nullptr;
        if(!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCSTR>(address),&owner)||owner!=expected)return false;
    }
    return true;
}
bool InstallLegacyShaderMemory(HMODULE module,ShaderMemoryLog log) {
    if(installed)return installed==module;
    auto* image=reinterpret_cast<BYTE*>(module);
    if(!module || !Profile(image)) { if(log)log("DZB2-SHADER d3dx9_25 memory profile unavailable; shader runtime unchanged.");return false; }
    auto** allocSlot=reinterpret_cast<void**>(image+0x10f8);
    auto** freeSlot=reinterpret_cast<void**>(image+0x10fc);
    if(*allocSlot!=reinterpret_cast<void*>(VirtualAlloc) || *freeSlot!=reinterpret_cast<void*>(VirtualFree)){
        if(log)log("DZB2-SHADER allocation imports differ; shader runtime unchanged.");return false;
    }
    createHeapAt=reinterpret_cast<CreateHeapAt>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"RtlCreateHeap"));
    if(!createHeapAt){if(log)log("SHADER160 native placed-heap API unavailable; shader runtime unchanged.");return false;}
    // Reserve high in the LOWER half, before the level loader fills it. No
    // physical RAM is committed until D3DX requests pages. Other modules retain
    // their original allocators and can use the host's full address space.
    for(uintptr_t end=0x70000000;end>=capacity+0x10000000;end-=granule) {
        auto* p=VirtualAlloc(reinterpret_cast<void*>(end-capacity),capacity,MEM_RESERVE,PAGE_NOACCESS);
        if(p){arena=static_cast<BYTE*>(p);break;}
    }
    if(!arena){if(log)log("DZB2-SHADER low-address reservation failed; shader runtime unchanged.");return false;}
    ExtraHeap first{};
    if(!CreateLowHeap(first)) {
        VirtualFree(arena,0,MEM_RELEASE);arena=nullptr;
        if(log)log("DZB2-SHADER low-address private heap unavailable; shader runtime unchanged.");return false;
    }
    shaderHeap=first.handle;heapBegin=first.begin;heapEnd=first.end;
    const auto crt=GetModuleHandleW(L"msvcrt.dll");
    crtFree=crt?reinterpret_cast<CrtFree>(GetProcAddress(crt,"free")):nullptr;
    crtSize=crt?reinterpret_cast<Size>(GetProcAddress(crt,"_msize")):nullptr;
    struct Import {size_t offset;const char* name;void* replacement;};
    const Import imports[]={
        {0x1240,"calloc",reinterpret_cast<void*>(LowCalloc)},
        {0x1244,"realloc",reinterpret_cast<void*>(LowRealloc)},
        {0x1248,"malloc",reinterpret_cast<void*>(LowMalloc)},
        {0x1254,"_strdup",reinterpret_cast<void*>(LowStrdup)},
        {0x1258,"free",reinterpret_cast<void*>(LowFree)},
        {0x12a4,"??2@YAPAXI@Z",reinterpret_cast<void*>(LowMalloc)},
        {0x12a8,"??3@YAXPAX@Z",reinterpret_cast<void*>(LowFree)}};
    bool valid=crtFree && crtSize;
    for(const auto& entry:imports)valid=valid && *reinterpret_cast<void**>(image+entry.offset)==reinterpret_cast<void*>(GetProcAddress(crt,entry.name));
    valid=valid && *reinterpret_cast<void**>(image+0x1160)==reinterpret_cast<void*>(HeapAlloc) &&
        *reinterpret_cast<void**>(image+0x1168)==reinterpret_cast<void*>(HeapFree);
    if(!valid){HeapDestroy(shaderHeap);VirtualFree(reinterpret_cast<void*>(heapBegin),0,MEM_RELEASE);shaderHeap=nullptr;heapBegin=heapEnd=0;VirtualFree(arena,0,MEM_RELEASE);arena=nullptr;
        if(log)log("DZB2-SHADER CRT/heap import ownership differs; shader runtime unchanged.");return false;}
    DWORD oldProtect=0;
    if(!VirtualProtect(image+0x1000,0x1000,PAGE_READWRITE,&oldProtect)) {
        HeapDestroy(shaderHeap);VirtualFree(reinterpret_cast<void*>(heapBegin),0,MEM_RELEASE);shaderHeap=nullptr;heapBegin=heapEnd=0;VirtualFree(arena,0,MEM_RELEASE);arena=nullptr;
        if(log)log("DZB2-SHADER import page not writable; shader runtime unchanged.");return false;
    }
    for(const auto& entry:imports)*reinterpret_cast<void**>(image+entry.offset)=entry.replacement;
    *reinterpret_cast<void**>(image+0x1160)=reinterpret_cast<void*>(LowHeapAlloc);
    *reinterpret_cast<void**>(image+0x1168)=reinterpret_cast<void*>(LowHeapFree);
    *allocSlot=reinterpret_cast<void*>(&Allocate);
    *freeSlot=reinterpret_cast<void*>(&Release);
    DWORD ignored=0;VirtualProtect(image+0x1000,0x1000,oldProtect,&ignored);
    memoryLog=log;installed=module;
    if(log)log("DZB2-SHADER d3dx9_25 guarded: private heap=%zu MiB below 2 GiB at %p.",heapCapacity/(1024*1024),shaderHeap);
    if(log)log("DZB2-SHADER compiler arena=%zu MiB reserved below 2 GiB at %p; committed on demand; EXE/driver allocators unchanged.",capacity/(1024*1024),arena);
    if(log)log("SHADER160 explicit low-address heap placement enabled; fragmented-space fallback down to 4 MiB; max %ld heaps / 1024 MiB.",maxExtraHeaps+1);
    return true;
}
bool Ready(){return installed!=nullptr;}
ShaderMemoryStats GetLegacyShaderMemoryStats() {
    AcquireSRWLockShared(&lock);
    ShaderMemoryStats stats{arena?capacity:0,active,peak,allocations,failures,static_cast<size_t>(InterlockedCompareExchange(&heapFailures,0,0))};
    ReleaseSRWLockShared(&lock);return stats;
}
}
}
