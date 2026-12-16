// Command-line mod selection only; never edit the game or its mod archives.
// Use the Windows argument parser so quoted absolute +modPath values work.
#include <shellapi.h>
#pragma comment(lib,"shell32.lib")
int NativeOpticMod(){
    static const int selected=[](){
        int count=0,result=0;wchar_t** args=CommandLineToArgvW(GetCommandLineW(),&count);
        if(!args)return result;
        for(int i=1;i+1<count;++i)if(!_wcsicmp(args[i],L"+modPath")){
            const wchar_t* value=args[++i];const wchar_t* leaf=value;
            for(const wchar_t* p=value;*p;++p)if((*p==L'/'||*p==L'\\')&&p[1])leaf=p+1;
            size_t n=wcslen(leaf);while(n&&(leaf[n-1]==L'/'||leaf[n-1]==L'\\'))--n;
            if(n==4&&!_wcsnicmp(leaf,L"dzb2",4))result=2;
            else if(n==5&&!_wcsnicmp(leaf,L"xpack",5))result=1;
        }
        LocalFree(args);return result;
    }();return selected;
}
inline bool NativeVehicleDecorativePicture(const char* name){
    return name&&!strcmp(name,"CROWSFramePictureNode");
}
