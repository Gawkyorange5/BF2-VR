// r179: move BF2's logical sound listener with the cinematic head pose.
// BF2's SoundRenderer copies the matrix/velocity before updating BF2Audio;
// BF2Audio also uses that position for distance culling. Moving OpenAL's
// listener alone would be too late and would double-transform source audio.
using ShellSoundUpdate=void(__thiscall*)(void*,int,const Mat*,const Vec*,unsigned);
ShellSoundUpdate originalShellSoundUpdate=nullptr;
SRWLOCK shellSoundLock=SRWLOCK_INIT;
struct ShellSoundSnapshot {Mat head{};ULONGLONG tick=0;} shellSoundSnapshot;
std::atomic<bool> shellSoundWasActive{false};
bool shellSoundProfile=false;

void PublishShellSound(const Runtime::Frame& frame,ULONGLONG tick){
    const Mat head=Compose(shellFlight.camera,shellFlight.tracking,frame.head,Config().units);
    AcquireSRWLockExclusive(&shellSoundLock);
    shellSoundSnapshot.head=head;
    shellSoundSnapshot.tick=Rigid(head)?tick:0;
    ReleaseSRWLockExclusive(&shellSoundLock);
}
bool ReadShellSound(Mat& head){
    // Snapshot only: no native object/weak-handle reads on an audio callback.
    if(!shellSoundProfile||!ShellPublished())return false;
    AcquireSRWLockShared(&shellSoundLock);
    const auto snapshot=shellSoundSnapshot;
    ReleaseSRWLockShared(&shellSoundLock);
    if(!snapshot.tick||snapshot.tick!=shellPublished.load()||!ShellPublished()||!Rigid(snapshot.head))return false;
    head=snapshot.head;return true;
}
void __fastcall ShellSoundUpdateHook(void* self,void*,int elapsed,const Mat* nativeHead,const Vec* nativeVelocity,unsigned nativeFlags){
    Mat head{};const Vec velocity{};
    const bool following=Value<void*>(self)==game+0x53C028&&ReadShellSound(head);
    if(following!=shellSoundWasActive.exchange(following))
        Log("SHELL179 audio listener=%s",following?"cinematic head":"native camera");
    // The original copies these arguments into its own persistent storage.
    // Do not lend BF2Audio stack pointers, edit the game camera, change volume,
    // or give the listener a supersonic velocity/Doppler shift.
    originalShellSoundUpdate(self,elapsed,following?&head:nativeHead,following?&velocity:nativeVelocity,nativeFlags);
}
bool InstallShellSound(){
    // BF2 SoundRenderer::update(time, world matrix, velocity, flags), ret 16.
    // Six-byte trampoline contains whole instructions and no relative operand.
    const BYTE entry[]={0x55,0x8B,0xEC,0x56,0x8B,0xF1};
    const BYTE copy[]={0xE8,0x17,0xC6,0xC7,0xFF}; // copy Mat into self+78
    const BYTE bind[]={0x8D,0x8E,0xA8,0,0,0,0x51,0x8B,0xC8,0xFF,0x52,0x2C};
    const BYTE tail[]={0x5E,0x5D,0xC2,0x10,0};
    shellSoundProfile=shellProfile&&Value<void*>(game+0x53C028,0x14)==game+0x3DEAE0&&
        Match(game+0x3DEB44,copy,sizeof(copy))&&Match(game+0x3DEB76,bind,sizeof(bind))&&
        Match(game+0x3DEC05,tail,sizeof(tail))&&
        Jump(game+0x3DEAE0,entry,sizeof(entry),(void*)&ShellSoundUpdateHook,(void**)&originalShellSoundUpdate);
    Log("SHELL179 native audio-listener profile=%d; both presets; original game mix retained",shellSoundProfile?1:0);
    return shellSoundProfile;
}
