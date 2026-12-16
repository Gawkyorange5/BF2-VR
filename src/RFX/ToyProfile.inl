// Read the small ZIP comment emitted by the local vehicle builder. BF2
// consumes the same file, so seats cannot inherit a different build's scale.
struct ToyProfile {
    struct Item { char name[80]{}; float size=1.f; };
    Item items[96]{};
    unsigned count=0;
    float Find(const char* name) const {
        for(unsigned i=0;i<count;++i)
            if(!_stricmp(name,items[i].name))return items[i].size;
        return 1.f;
    }
};
const ToyProfile& InstalledToyProfile(){
    static const ToyProfile profile=[](){
        ToyProfile result{};
        wchar_t path[MAX_PATH]{};
        const wchar_t* mod=ToyModPath();
        if(*mod&&wcslen(mod)+16<MAX_PATH)swprintf_s(path,L"%s/ToyObjects.zip",mod);
        FILE* file=nullptr;
        if(!*path||_wfopen_s(&file,path,L"rb")||!file)return result;
        char tail[8193]{};
        size_t length=0;
        if(!fseek(file,0,SEEK_END)){
            const long size=ftell(file);
            if(size>=22&&!fseek(file,-std::min(size,8192L),SEEK_END))
                length=fread(tail,1,8192,file);
        }
        fclose(file);
        for(size_t i=0;i+22<=length;++i){
            if(memcmp(tail+i,"PK\x05\x06",4))continue;
            const unsigned bytes=(unsigned char)tail[i+20]+256u*(unsigned char)tail[i+21];
            if(i+22+bytes!=length||bytes<13||memcmp(tail+i+22,"BF2VR_TOYS_1\n",13))continue;
            char* cursor=tail+i+35;
            while(*cursor){
                char* end=strchr(cursor,'\n');
                if(!end||result.count>=96)return ToyProfile{};
                *end=0;
                if(!strncmp(cursor,"linked ",7)){cursor=end+1;continue;}
                int percent=0;char extra=0;auto& entry=result.items[result.count];
                if(sscanf_s(cursor,"%79s %d %c",entry.name,(unsigned)sizeof(entry.name),&percent,&extra,1u)!=2||
                   (percent!=100&&percent!=25&&percent!=10&&percent!=5))return ToyProfile{};
                entry.size=percent/100.f;++result.count;cursor=end+1;
            }
            break;
        }
        return result;
    }();
    return profile;
}
