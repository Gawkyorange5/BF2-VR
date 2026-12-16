// Bind a verified local instance for this stereo pair. The hand and the gear
// replica share GPU resources, but have different native packets and cameras.
struct OpticDraw {
 int host=0,donor=0;
 void *source=nullptr,*materials[32]{};
} opticSwap;
void* opticHeldWeapon=nullptr;
std::vector<OpticDraw> gearOpticDraws;
struct OpticGpu {
 IDirect3DStateBlock9* state=nullptr;

 IDirect3DIndexBuffer9* keep[32]{};
 int donor=0;
 ULONGLONG retry=0;
} opticGpu[WeaponOptics::count];
std::vector<IDirect3DTexture9*> opticTextures;
void ClearGearOpticDraws(){gearOpticDraws.clear();}
void ReleaseOpticResources(OpticGpu& s){
 for(auto& b:s.keep){if(b)b->Release();b=nullptr;}
 if(s.state)s.state->Release();
 s={};
}
void ReleaseOpticGPU(){
 opticSwap={};opticHeldWeapon=nullptr;ClearGearOpticDraws();
 for(auto& resources:opticGpu)ReleaseOpticResources(resources);
 for(auto* t:opticTextures)if(t)t->Release();opticTextures.clear();
}
int HeldOpticHost(){
 if(!handWeapon||!handOwner||!pairFrame.focused||Value<void*>(handWeapon,0x28)!=handOwner||
    InventoryItem(handOwner,Value<int>(handOwner,0x1E0))!=handWeapon)return 0;
 char name[80]{};if(!ReloadName(handWeapon,name))return 0;
 const auto id=WeaponOptics::Find(name);
 return WeaponOptics::Installed().Receiver(id)?id:0;
}
Vec OpticShift(int host,int donor){
 auto& c=WeaponOptics::Installed();
 const auto& h=c.assets[host];const auto& d=c.assets[WeaponOptics::Model(donor)];
 return WeaponOptics::FittedOffset({h.mount[0]-d.mount[0],h.mount[1]-d.mount[1],h.mount[2]-d.mount[2]},c.Fit(host,donor));
}
bool BindSelectedOptic(IDirect3DDevice9* dev,void* mesh,int h,int d,OpticDraw& binding){
 using namespace WeaponOptics;
 if(!FindScopeProfile(sights[d].name))return false;
 if(Value<void*>(mesh)!=render+0x21B350||Value<unsigned>(mesh,0x28c)!=0||Value<unsigned>(mesh,0x290)!=0)return false;
 auto& sections=Installed().assets[h].sections;
 auto list=Value<void*>(mesh,0x288);auto first=Value<uintptr_t>(list,4),end=Value<uintptr_t>(list,8);
 if(!first||end<first||end-first!=sections.size()*sizeof(void*))return false;
 void* materials[32]{};
 if(!Copy(materials,(void*)first,end-first))return false;
 for(unsigned i=0;i<sections.size();++i)
  if(!MountedMaterialMatches(materials[i],{sections[i].vertices,sections[i].triangles}))return false;
 auto& s=opticGpu[h];
 if(s.donor!=d){
  if(GetTickCount64()<s.retry)return false;
  ReleaseOpticResources(s);
  const auto& c=Installed();opticTextures.resize(c.textures.size());
  bool good=SUCCEEDED(dev->CreateStateBlock(D3DSBT_ALL,&s.state));
  for(const auto& part:c.assets[Model(d)].sections)if(good&&!part.housing.empty()&&!opticTextures[part.texture]){
   const auto& tex=c.textures[part.texture];
   good=SUCCEEDED(D3DXCreateTextureFromFileInMemoryEx(dev,tex.data(),(UINT)tex.size(),D3DX_DEFAULT,D3DX_DEFAULT,D3DX_DEFAULT,
      0,D3DFMT_UNKNOWN,D3DPOOL_DEFAULT,D3DX_DEFAULT,D3DX_DEFAULT,0,nullptr,nullptr,&opticTextures[part.texture]));
  }
  for(unsigned i=0;good&&i<sections.size();i++){
   const auto& ids=sections[i].keep;if(!ids.empty())good=MaskBuffer(dev,s.keep[i],ids.data(),(unsigned)ids.size()/3)!=nullptr;
  }
  if(!good){ReleaseOpticResources(s);s.retry=GetTickCount64()+5000;return false;}
  s.donor=d;
  Log("OPTICS stock receiver=%s sight=%s original first-person mesh verified",sights[h].name,sights[d].label);
 }
 binding.host=h;binding.donor=d;binding.source=mesh;memcpy(binding.materials,materials,sizeof(materials));
 return true;
}
void PrepareOpticSwap(IDirect3DDevice9* dev){
 opticSwap={};opticHeldWeapon=nullptr;
 if(!pair||!dev||!bodyProfile||!Config().hands||!WeaponOptics::Installed().enabled||!LocalAlive()||
    !scopeAvailable||!Tuning().gunScopes||InventoryStowed(Soldier())||shellPairActive)return;
 // BF2 can deploy the new mesh before the next tracked-hand pose is published.
 auto owner=Soldier();
 auto weapon=InventoryItem(owner,Value<int>(owner,0x1E0));
 char name[80]{};
 if(!pairFrame.focused||!weapon||Value<void*>(weapon,0x28)!=owner||!ReloadName(weapon,name))return;
 const int h=WeaponOptics::Find(name),d=WeaponOptics::Installed().EquippedSight(h);
 if(d&&BindSelectedOptic(dev,Value<void*>(weapon,0x38),h,d,opticSwap))opticHeldWeapon=weapon;
}
GearMesh* GearWithSelectedOptic(IDirect3DDevice9* dev,void* weapon,int slot){
 auto source=Value<void*>(weapon,0x38);
 const auto& catalog=WeaponOptics::Installed();
 char name[80]{};
 if(dev&&bodyProfile&&Config().hands&&catalog.enabled&&Tuning().gunScopes&&ReloadName(weapon,name)){
  const int h=WeaponOptics::Find(name),d=catalog.EquippedSight(h);
  if(d){
   auto* replica=GearFor(source,slot,true);
   OpticDraw draw{};
   if(replica&&BindSelectedOptic(dev,replica->instance,h,d,draw)){
    if(replica->opticRestId!=h){
     const auto& rest=catalog.assets[h].rest;
     for(int p=1;p<replica->parts;++p){
      if(p<(int)rest.size())memcpy(&replica->rest[p],rest[p].data(),sizeof(Mat));
      else replica->rest[p]=Identity();
     }
     replica->opticRestId=h;
    }
    gearOpticDraws.push_back(draw);
    return replica;
   }
  }
 }
 return GearFor(source,slot);
}
bool DrawSwappedWeapon(void* effect,void* packet){
 if((!opticSwap.source&&gearOpticDraws.empty())||!eyeActive||scopePass||activeEye<0||activeEye>1)return false;
 auto worldParameter=Value<void*>(packet,0x118);
 const OpticDraw* draw=nullptr;
 const bool held=opticSwap.source&&worldParameter==(BYTE*)opticSwap.source+0x34&&Value<void*>(opticHeldWeapon,0x38)==opticSwap.source;
 if(held)draw=&opticSwap;
 else for(const auto& gear:gearOpticDraws)if(worldParameter==(BYTE*)gear.source+0x34){draw=&gear;break;}
 if(!draw||opticGpu[draw->host].donor!=draw->donor)return false;
 auto& parts=WeaponOptics::Installed().assets[draw->host].sections;
 void* material=Value<void*>(packet);
 for(unsigned i=0;i<parts.size();i++)if(draw->materials[i]==material){
  auto& part=parts[i];
  if(!MountedMaterialMatches(material,{part.vertices,part.triangles}))return false;
  if(!part.untouched&&part.keep.empty())return true;
  // Submit the housing on a surviving receiver material, even on iron-sight
  // weapons and on models whose entire original optic occupied its own material.
  unsigned anchor=0,largest=0;
  for(unsigned j=0;j<parts.size();j++){
   const unsigned kept=parts[j].untouched?parts[j].triangles:(unsigned)parts[j].keep.size()/3;
   if(kept>largest){anchor=j;largest=kept;}
  }
  if(part.untouched&&i!=anchor)return false;
  Mat drawn{};if(!Read(Value<void*>(Value<void*>(draw->source,0x25c)),0,drawn)||!Rigid(drawn))return false;
  auto dev=Value<IDirect3DDevice9*>(effect,0x14c);auto cache=Value<void*>(render,0x23b984);
  if(!dev||!cache)return false;
  if(part.untouched)originalBodyDraw(effect,packet);
  else {
   reinterpret_cast<void(__thiscall*)(void*)>(render+0x26cb0)(cache);
   IDirect3DIndexBuffer9* original=nullptr;
   if(FAILED(dev->GetIndices(&original)))return false;
   bool ok=SUCCEEDED(dev->SetIndices(opticGpu[draw->host].keep[i]))&&SUCCEEDED(dev->DrawIndexedPrimitive(D3DPT_TRIANGLELIST,
      Value<int>(material,0x164),0,part.vertices,0,(UINT)part.keep.size()/3));
   ok=SUCCEEDED(dev->SetIndices(original))&&ok;if(original)original->Release();
   if(!ok)return false;
  }
  if(i!=anchor)return true;
  const auto& gpu=opticGpu[draw->host];
  const auto& asset=WeaponOptics::Installed().assets[WeaponOptics::Model(draw->donor)];
  const auto& view=views[held?1:0];
  WeaponOptics::DrawHousing(dev,gpu.state,opticTextures,asset,OpticShift(draw->host,draw->donor),drawn,view.eye,view.projection);
  return true;
 }
 return false;
}
