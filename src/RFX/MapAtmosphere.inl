// Called on the serialized native render path before the first eye. Script
// commands are issued only on a change. The fog range is scoped to the pair.
struct MapAtmosphere {
    bool active=false;
    void* terrain=nullptr; void* post=nullptr;
    int time=0,weather=0; ULONGLONG nextCheck=0;
    std::string level;float originalRange[4]{};
    Atmosphere::Values base{},last{};
    static std::string Trim(const std::string& s){
        auto a=s.find_first_not_of(" \t\r\n\""),b=s.find_last_not_of(" \t\r\n\"");return a==s.npos?std::string():s.substr(a,b-a+1);
    }
    std::string CurrentLevel(){
        const std::string path=Trim(DICE::invoke("SettingsManager.stringGet GLGameLevelPath"));
        auto leaf=Atmosphere::Leaf(path);
        if(!leaf.empty()&&leaf.size()<128&&leaf.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-. ")==leaf.npos){
            if(path.find_first_of("/\\")!=path.npos)return leaf;
            for(const auto& m:Atmosphere::Installed().maps)if(m.name==leaf)return leaf;
        }
        return {};
    }
    void Update(int requestedTime,int requestedWeather){
        if(!active&&!requestedTime&&!requestedWeather)return;
        if(!DICE::detail::g_pMainConsole||!viewDistanceProfile)return;
        auto* currentTerrain=Value<BYTE*>(render,0x24B930);
        auto* currentPost=Value<BYTE*>(render,0x23F7C0);
        if(!currentTerrain||!currentPost||Value<void*>(currentPost)!=render+0x1E2E34)return;
        const auto& library=Atmosphere::Installed();
        const auto now=GetTickCount64();
        bool newMap=!active||currentTerrain!=terrain||currentPost!=post;
        const bool changed=requestedTime!=time||requestedWeather!=weather;
        if(!newMap&&!changed&&now<nextCheck)return;
        const auto name=CurrentLevel();nextCheck=now+2000;
        newMap=newMap||(!name.empty()&&name!=level);
        float fog[4]{};const bool haveFog=Copy(fog,currentPost+0x34,sizeof(fog));
        if(name.empty()&&haveFog&&memcmp(fog,originalRange,sizeof(fog))!=0)newMap=true;
        if(!newMap&&!changed)return;
        if(newMap){
            terrain=currentTerrain;post=currentPost;level=name;
            if(haveFog)memcpy(originalRange,fog,sizeof(fog));
            base=Atmosphere::Resolve(library.maps,library.mod,level,haveFog?fog:nullptr);
            // Prefer the live value where the console implements a getter.
            // A setter without a readable original is left alone on unknown maps.
            for(int i=0;i<Atmosphere::FogRange;++i){
                const auto live=Trim(DICE::invoke(Atmosphere::commands[i]));
                if(Atmosphere::Valid(i,live))base[i]=live;
            }
            last=base;
        }
        const auto* custom=library.Custom(requestedTime);
        auto desired=Atmosphere::Select(base,requestedTime,requestedWeather,custom);
        // These DDS files are copied from the player's own SF archive by Setup.
        // The native skydome resolves a loose texture in the Common sky directory without
        // mounting an expansion archive over the active mod.
        if(library.mod=="bf2"&&custom&&!base[Atmosphere::Sky].empty()){
            desired[Atmosphere::Sky]=std::string("common\\textures\\sky\\bf2vr_sf_")+Atmosphere::scenarios[requestedTime-4].level;
        }
        int applied=0;
        for(int i=0;i<Atmosphere::FogRange;++i)if(!desired[i].empty()&&last[i]!=desired[i]){
            const auto result=Trim(DICE::invoke(std::string(Atmosphere::commands[i])+" "+desired[i]));
            if(result.size()>0)Log("ATMOSPHERE native %s -> %.160s",Atmosphere::commands[i],result.c_str());
            last[i]=desired[i];++applied;
        }
        Log("ATMOSPHERE level=%s mod=%s time=%d weather=%d changed=%d restorable=%d",level.c_str(),library.mod.c_str(),requestedTime,requestedWeather,applied,
            (int)std::count_if(base.begin(),base.begin()+Atmosphere::FogRange,[](const std::string& s){return !s.empty();}));
        time=requestedTime;weather=requestedWeather;active=time!=0||weather!=0;
    }
} mapAtmosphere;
