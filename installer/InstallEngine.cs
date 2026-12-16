using System;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Diagnostics;
using System.Collections.Generic;
using System.Web.Script.Serialization;

namespace BF2VR {
 public sealed class InstalledFile { public string Target,Backup,OriginalHash,InstalledHash; }
 public sealed class InstallState { public string Version="vehicle-camera-editor-3",Game,Profile,PreviousState,ShortcutMod; public List<InstalledFile> Files=new List<InstalledFile>(); public bool Complete; public List<string> SkyDirectories=new List<string>(); }
 public sealed class InstallEngine {
  public const string StateFolder=".bf2-vr";
  public static readonly string[] GameFiles={"bf2-vr-dzb2-optics.bin","bf2-vr-weapon-optics.bin","bf2-vr-map-atmospheres.txt","BF2-VR.exe","RFX.dll","openxr_loader.dll","stl_8_wrapper.dll","BF2-VR-Settings.exe","vr_stereo.ini","BF2-VR-README.txt","BF2-VR-DZB2.exe","Launch DZB2 VR.cmd","dinput8.dll"};
  public Action<string> Log=delegate{};
  // Only used by the separate local verification executable for rollback checks.
  internal int FailAfter=-1;
  static string Full(string p){return Path.GetFullPath(p).TrimEnd(Path.DirectorySeparatorChar,Path.AltDirectorySeparatorChar);}
  static string HashFile(string p){return PeImage.Hash(File.ReadAllBytes(p));}
  static JavaScriptSerializer Json(){return new JavaScriptSerializer{MaxJsonLength=1000000};}
  static void RejectLinks(string p){for(var d=new DirectoryInfo(Directory.Exists(p)?p:Path.GetDirectoryName(p));d!=null;d=d.Parent)if(d.Exists && (d.Attributes&FileAttributes.ReparsePoint)!=0)throw new IOException("For predictable backups, choose a game/profile folder without directory links: "+p);if(File.Exists(p)&&(File.GetAttributes(p)&FileAttributes.ReparsePoint)!=0)throw new IOException("Cannot replace a linked file: "+p);}
  public static void Closed(){
   var running=new List<string>();
   foreach(var p in Process.GetProcesses()){using(p){try{
    string n=p.ProcessName;
    if(n.Equals("BF2",StringComparison.OrdinalIgnoreCase)||n.Equals("BF2-VR",StringComparison.OrdinalIgnoreCase)||n.Equals("RFX",StringComparison.OrdinalIgnoreCase)||n.Equals("BF2-VR-Settings",StringComparison.OrdinalIgnoreCase))running.Add(n+" (PID "+p.Id+")");
   }catch(InvalidOperationException){}catch(System.ComponentModel.Win32Exception){}}}
   if(running.Count>0)throw new IOException("Installation/removal is waiting for these programs to close: "+String.Join(", ",running)+".\r\nExit them normally, then try again. This message is separate from the game-version compatibility check.");
  }
  static byte[] Resource(string name){using(var s=QuestBundle.OpenPcvrResource(name)){if(s==null)throw new FileNotFoundException("Installer resource missing: "+name);using(var m=new MemoryStream()){s.CopyTo(m);return m.ToArray();}}}
  public static string DocumentsProfiles(){return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments),"Battlefield 2","Profiles");}
  public static string[] Profiles(){string p=DocumentsProfiles();return Directory.Exists(p)?Directory.GetDirectories(p).Where(d=>System.Text.RegularExpressions.Regex.IsMatch(Path.GetFileName(d),"^[0-9]{4}$")&&File.Exists(Path.Combine(d,"Controls.con"))).ToArray():new string[0];}
  static void Save(string dir,InstallState s){string target=Path.Combine(dir,"install.json"),tmp=target+".tmp";File.WriteAllText(tmp,Json().Serialize(s));if(File.Exists(target))File.Replace(tmp,target,null);else File.Move(tmp,target);}
  static IEnumerable<string> SkyFolders(string folder){
   string dir=Path.Combine(folder,"mods","bf2");
   foreach(string part in new[]{"Common","Textures","Sky"}){dir=Path.Combine(dir,part);yield return Full(dir);}
  }
  static void PrepareSkyFolders(string folder,string stateDir,InstallState state){
   foreach(string dir in SkyFolders(folder)){
    RejectLinks(dir);if(Directory.Exists(dir))continue;
    state.SkyDirectories.Add(dir);Save(stateDir,state);Directory.CreateDirectory(dir);
   }
  }
  void Put(string staging,string target,string stateDir,InstallState state){
   RejectLinks(target);var f=new InstalledFile{Target=Full(target),InstalledHash=HashFile(staging)};
   if(File.Exists(target)){f.Backup=state.Files.Count.ToString("D3")+".bak";f.OriginalHash=HashFile(target);File.Copy(target,Path.Combine(stateDir,"backup",f.Backup),false);}
   state.Files.Add(f);Save(stateDir,state); // journal BEFORE changing a user file
   // Commit a complete sibling file atomically; interrupted writes never leave
   // a partially copied DLL at the game's load path.
   if((File.Exists(target)?HashFile(target):null)!=f.OriginalHash)throw new IOException("File changed during installation: "+target);
   string pending=target+".bf2-vr-write-"+Guid.NewGuid().ToString("N");
   try{File.Copy(staging,pending,false);if(HashFile(pending)!=f.InstalledHash)throw new IOException("Staged write did not match.");if(File.Exists(target))File.Replace(pending,target,null);else File.Move(pending,target);}finally{if(File.Exists(pending))File.Delete(pending);}
   if(HashFile(target)!=f.InstalledHash)throw new IOException("Installed file did not match: "+target);
   Log("Installed "+Path.GetFileName(target));
   if(FailAfter==state.Files.Count)throw new IOException("Verification-only simulated write failure.");
  }
  public void Install(string folder,string profile,bool shortcut,string mod,int resolution=-1,bool steam=false){
   using(var gate=new MaintenanceGate(folder)){InstallCore(folder,profile,shortcut,mod,resolution,steam);}
  }
  void InstallCore(string folder,string profile,bool shortcut,string mod,int resolution,bool steam){
   ResolutionChoice.Validate(resolution);
   folder=Full(folder);Closed();PeImage.ValidateGame(folder);RejectLinks(folder);
   if(profile!=null){profile=Full(profile);
#if !INSTALLER_VERIFY
   if(!Profiles().Any(p=>String.Equals(Full(p),profile,StringComparison.OrdinalIgnoreCase)))throw new IOException("Select an existing BF2 Documents profile.");
#endif
   if(!File.Exists(Path.Combine(profile,"Controls.con")))throw new IOException("Select an existing BF2 profile after first running BF2 flat-screen.");RejectLinks(profile);}
   if(mod==null || !System.Text.RegularExpressions.Regex.IsMatch(mod,"^[a-zA-Z0-9_-]+$") || !Directory.Exists(Path.Combine(folder,"mods",mod)))throw new IOException("Choose an installed mod.");
   string installedRuntime=Path.Combine(folder,"RFX.dll");
   if(File.Exists(installedRuntime)){
    string code=new PeImage(File.ReadAllBytes(installedRuntime)).TextHash();
    if(!new[]{"0200918884f280aae7ceb55a830702128c438333d9a687c6823f8ce80e38c318","04c759e95c90c7445827914d77dd485ef71b762f376da7a84004e21e9cb20905","086ef26fc98716be56b477cb396ddb858399937c6ee52b988db9c535f55ed8c1","0dc62d84be9ef94f343ee6c08aeebf5bc3116c7878e387823b5fea48f673cd74","13c7bceda2944c602489a14bafbfb2605e3cc36e988002da86d31dbe51d86717","13c95525d88c73cd6224dff81b0b44f1bcd0891abc68c75abb0bbe4a83f5810d","14f8e8420e67aef804387ab5ed73fe2d7ed9aa51bc5671578e89479a6ebe77df","1659ea4f64a44b567cd27b4fb8fa4f87babd2568d6220f10d958776c67c41341","1b4ed963be038a22d9e56ac63ac0bd50200029c6dba2b204d9cc6607d7a8811e","224d093e71c4565d0097a9e930256a8d4cc85e9ac2c5f58ed56795ff5953029f","2404d307e03cff39e61d0856a3a07f2d36017bb37b3da8070b80f947c44a1a3b","25329c6dad773c9238ce4b75eef204dce0215c4c5bfdd426accd2f98a34010b9","25bda20576a04f0102262e5044ecaf830e1cc83160f7cb9aa35a7d9c0100b724","273dd8713fa8cbad207858e5e0894c5ead196d5dd0a53f4d7ae5d6a91823d9eb","2b9ce694c02a00b1444286a883012b27e0859ec754bba616a967edd94c878556","2d98e5744ff4b0fdced16dd008dddc17827540051eb5fb3c062af6fea2788d25","3097848931c164e35eccee873bac0a02005b6876ee01a79bd8f7a288fffd0690","35b60ea1144765c370456298b857bc527cf405e5594a5de3d328f7878602440e","3654900be4d99dbbb9494fcb08a1a1917acc781259d025a621d75e6e28a32965","38251167ca831e14dec69ef52581b9958d144cb294d7e69196c4692ce0ed31d2","39a857ff683e583e39555b165920cb2760372081c4fed6e56af3b782ba90cd42","3ef2c013bb9514939051fde5b0e32bd8cd2b4acd5ca4e67b1828529df8a75e74","47210e55dd989dedb8945c6264c6a9d80818767423572237d821cc9ef3c2261b","498bffc3cd5e99118c69c050a6d65e52368091b7fc2677329d9ccd735f1cad9d","4cb182e37da88657929d1ee4dd9db1a7363aa9a8fa1e4246267d4caf794dd936","5466c5e7994a056ed25bd4284b94d769a6f00ff21fd0d694ea0f67d7392b97d9","56554e7ca1278239d1524feeb1fb261de95280ae6238264b8b3975a2ce908a0d","56f744499421a61d0b286cfbfe83899cee8abee4cde3d1af36c71eb4b9deb8f2","5a574bde52cccc8fb78c2202b232bd0533bd5372241a092864d4a995c5cbda47","5b27adff6dc4ee5a08f01ca72918f3c64f40aa6b6b22ee0cee9173cb0121d0d9","5f96d9aeaad9b6632f581cd16a7ee3ced2996d7140f271b513ed835ef06db805","6589cc1221da5d89e5931816c37ca00223f22ce4fd8aa6fe5dc666385e4eb532","674c9be62695393f4999bf5c48826dafcee0e2d1b0ce48f57a4f227198bcb925","695d00b29810960e8fd963f680cd961e10582e1778e7a0d46c3585a4fe63ce5a","6b1ba7d3e2e9af8300280c15cfd237a27180d72700f06b70cb6c94d3c1490ee5","73cd7f951c90f06502bcd19c96448949091e03913dd96b17e9b1c0a593f50780","843b0feebd04b6d426e31393c13267e908527aae52a92328be50711eaec2a8be","8a81a1066cdcad1569c65b0c049ee7291a6f0261248dde5f7b1f4e33ceb11928","8ac31c3ec08e5f0bdac23bc706bff2ac73ba60f6e04bb1eb7a7aba14fcbff19e","8c500e1b3be73b111525b00f574aa403c1006283caa203589cc3ebb4d10bafe5","8f65950c7d8250d88b9fc52495f35809aa876e67aa113159ab1f471960c67dd4","9044e60da5583aacc6c7d16956952bad1001804cf25ab296b25a0c6b6f97e156","9262cbd6104a582f9d4d45d152a6be935093191bc4ed3d6d66c1a97124d5b53b","a04244e978d3888f075d0abd6e06afd9a4d6d8d24f33fc1bdd209d52fcc8488c","a1459b7647aaf2bfa95d0ec3b1655444fe4d2d17f970d3328ee27939ff3a8ad5","a70be4dd78fd20f6ee179d81fbcff61a07c558adeac6579e1fbfc2d65138f37e","ae96ef51de0b9a1b54ee7259d2840d7938041145061b66b08cb49eea9ae3a816","af229b4e010bfb04e3bd9474268cac3baa1b4fb2447759ca2541fd11d523d8ff","be0f823d65a212ec5f5a2bc38559476635f7cc89fed4b38a2b92664d2d66bcbc","c1baf68ac3b70ead5801084211a4d8951211abc6503871ea2d326b0d07ca7345","c70d652c9d6f99cbb5d858adb1e11b2a1073bc0572763d320327e770a097adba","c95b7c9b77af4cd3367c04e64b33228affb2f58f684df7ac3a6b2d111cb54e3a","d34052963f47ca9d814fbc1c6cba11dc57d5e207b8d59e0c453041d514d1cca9","d36093c608241a5a253a4fdd86954db48556d2aee75ccc4d42f4958866238c61","d5d9a6862ba729cdab257addbf6e0b344b380b4770a35173ba8ef7081b9ce5dd","da2b6053a27b773e8707dde92853af7019c9d4cd7726cfaf07eabeea98477edf","dadb62cc011867355f6811b14bf7e738960ba7f84a8baf66372da331b0275a05","dcc5ad5af0848351a11ecdd7ae00a73d908aea80d0498f4e4a86a209132ae03c","e598703d8911e3745b4bab2564ac2a9f8a79d00386ee56bc6f29b80ddb1b5bfe","ea0ded609ac7a2f6482beaf3b7be6ecf82137635a13dfbb5af7fb3f75ef9bde2","edef6e4cd13c21fd78002a2181b6ce0cbe34dd47eb572f2e5a57dd3096c25333","f589d945a915ada33b134dbe8024bc9eb6f83fd51179c134b7929b581f05e26b","f824ba53583c621c68533a0c94ef8808d8abcd6d16ab136a32eaa17fcc19ad38","fca41bfd482490b5334a5f3e65c42e292b149a1789994cb79c6d875459bef593","fed89a381a9f9b562d770b5b4e978c6549f75ad85f37f27f88339780fee728c9","16b442d32e11f35648056ab956a3119f49f8aab82d8b0f562dcbf8d6c26482d4","ce2f64d1036951b32871321fc1361bc234f83c4c0ee535d4c080e3a1ecdddc2d","cdb07ae911806b4274b535d86265c26565931ca2c555f762a5306284dd7f4dda","ea4a9fb078b25eab4cacaae60a6d8881f726db931888b83c9487f31766abdf24","29fceb7a0693ebc09a1ccc170b735c55368da28983d61b2fc351913d42eed4f9","bd05c4afa8f1f04029f131bc886e5dc091c6c15c41caeeec4fe391bf2865de57","5afe270101fc469c91083dd094202520290c2baa1cef03564f6872b5242f7499","f9121326fcaaa89a00d37568988bb422af3d353ea3bb3bc641694489e0a30f41","aef5d79ad9905eda6edd5860a64c651c2b64fd83ad6b42f6e1c5c8dfae29ec3e","dedcdfa03af324ffc8926def9eb3907baee152c1d762d3a2ce59768207f0a806","4b74eb0cdfd2750db2e907d3b725cd7139f8d752e6b0abc303cc9ad3cd63e8ed","94ad651e3648df7c6bb13742bb1554fcf765562b2ed36122c49406a0cca31362","e838948efd9b04262f197fad32305316bdfb3671503da82ffa1094a694629205","1e2eeb6076e8bf3e28ef847328d023f9df63aae0bbdbb5d0919db1b624ba56fa","f922bf3f517fca6646b581cf2dd790150ea3890bc8fa4ea76fa67a2accbe85b7","e8dae8c8da931d3ae80ff83f3296e203eed4eec426b230111d74414e7fed85b4"}.Contains(code))throw new IOException("Setup could not identify the installed VR runtime. Code ID: "+code+". Save a compatibility report from Setup to identify this build.");
   }
   if(steam&&File.Exists(Path.Combine(folder,"dinput8.dll"))&&HashFile(Path.Combine(folder,"dinput8.dll"))!=PeImage.Hash(Resource("payload.dinput8.dll")))throw new IOException("Another dinput8.dll loader is already installed. It was not replaced.");
   string stateDir=Path.Combine(folder,StateFolder);string previous=null;
   if(Directory.Exists(stateDir)){
    RejectLinks(stateDir);var old=Json().Deserialize<InstallState>(File.ReadAllText(Path.Combine(stateDir,"install.json")));ValidateState(stateDir,old,folder);
    if(!old.Complete)throw new IOException("Restore the unfinished installation before updating.");
    previous=".bf2-vr-history-"+Guid.NewGuid().ToString("N");Directory.Move(stateDir,Path.Combine(folder,previous));
   }
   Directory.CreateDirectory(stateDir);Directory.CreateDirectory(Path.Combine(stateDir,"backup"));string stage=Path.Combine(stateDir,"stage");Directory.CreateDirectory(stage);
   var state=new InstallState{Game=folder,Profile=profile,PreviousState=previous,ShortcutMod=shortcut?mod:null};Save(stateDir,state);
   try{
    Log("Checking BF2 1.5 and preparing a separate VR executable...");
    var files=new Dictionary<string,byte[]>();
    files.Add("bf2-vr-map-atmospheres.txt",MapAtmospheres.Build(folder,files));
    WeaponOptics.AddFiles(folder,System.Text.Encoding.UTF8.GetString(Resource("weapon-optics-recipes.json")),files,Log);
    files.Add("BF2-VR.exe",LargeAddress(new PeImage(File.ReadAllBytes(Path.Combine(folder,"BF2.exe"))).AddRfxImport()));
    foreach(string name in new[]{"RFX.dll","openxr_loader.dll","stl_8_wrapper.dll","BF2-VR-Settings.exe","BF2-VR-README.txt"})files.Add(name,Resource("payload."+name));
    if(File.Exists(Path.Combine(folder,"mods","DZB2","Mod.desc"))){
     foreach(string helper in new[]{"BF2-VR-DZB2.exe","Launch DZB2 VR.cmd"})files.Add(helper,Resource("payload."+helper));
    }
    if(steam)files.Add("dinput8.dll",Resource("payload.dinput8.dll"));
    // Existing VR preferences are retained; fresh players get the confirmed defaults.
    if(!File.Exists(Path.Combine(folder,"vr_stereo.ini")))files.Add("vr_stereo.ini",Resource("payload.vr_stereo.ini"));
    if((resolution!=-1||steam)&&File.Exists(Path.Combine(folder,"vr_stereo.ini")))files["vr_stereo.ini"]=File.ReadAllBytes(Path.Combine(folder,"vr_stereo.ini"));
    foreach(var p in files)File.WriteAllBytes(Path.Combine(stage,Path.GetFileName(p.Key)),p.Value);
    if(files.ContainsKey("vr_stereo.ini"))ResolutionChoice.Apply(Path.Combine(stage,"vr_stereo.ini"),resolution);
    if(steam)ResolutionChoice.EnableSteam(Path.Combine(stage,"vr_stereo.ini"));
    Log("Building reload sounds from your own game files...");
    var audio=ReloadAudioBuilder.Generate(folder,System.Text.Encoding.UTF8.GetString(Resource("audio-recipes.json")),Log);
    string dll=Path.Combine(stage,"RFX.dll");
    LocalArtwork.Prepare(folder,dll,Log);
    string before=new PeImage(File.ReadAllBytes(dll)).TextHash();ReloadAudioBuilder.Embed(dll,audio);
    if(new PeImage(File.ReadAllBytes(dll)).TextHash()!=before)throw new IOException("Resource generation unexpectedly changed VR code.");
    if(MapAtmospheres.SpecialForces.Any(level=>files.ContainsKey(MapAtmospheres.SkyFile(level))))PrepareSkyFolders(folder,stateDir,state);
    foreach(var p in files)Put(Path.Combine(stage,Path.GetFileName(p.Key)),Path.Combine(folder,p.Key),stateDir,state);
    if(profile!=null){string con=Path.Combine(stage,"Controls.con");File.WriteAllBytes(con,Resource("payload.Controls.con"));Put(con,Path.Combine(profile,"Controls.con"),stateDir,state);}
    if(shortcut){
     foreach(string selected in mod.Equals("bf2",StringComparison.OrdinalIgnoreCase)?new[]{"bf2"}:new[]{"bf2",mod}){
      string name=ShortcutName(selected),lnk=Path.Combine(stage,name);MakeShortcut(lnk,folder,selected,steam);Put(lnk,Path.Combine(DesktopDirectory(),name),stateDir,state);
     }
    }
    state.Complete=true;Save(stateDir,state);RemoveStage(stage);
#if !INSTALLER_VERIFY
    try{using(var k=Microsoft.Win32.Registry.CurrentUser.CreateSubKey(@"Software\BF2-VR")){k.SetValue("GameFolder",folder);}}catch(Exception registryError){Log("Installed; could not remember folder for the portable command: "+registryError.Message);}
#endif
    Log("Installed successfully. Launch Battlefield 2 VR from your desktop, or run BF2-VR.exe in the game folder.");
   }catch(Exception error){Log("Installation stopped: "+error.Message);try{Restore(stateDir,state,false);Log("Previous files restored.");}catch(Exception rollback){Log("Automatic restore needs attention: "+rollback.Message+". Keep "+stateDir+" and use Remove / Restore.");}throw;}
  }
  static byte[] LargeAddress(byte[] exe){int nt=BitConverter.ToInt32(exe,0x3c);ushort flags=BitConverter.ToUInt16(exe,nt+22);Buffer.BlockCopy(BitConverter.GetBytes((ushort)(flags|0x20)),0,exe,nt+22,2);return exe;}
#if INSTALLER_VERIFY
  internal static string VerifyDesktop;
#endif
  static string DesktopDirectory(){
#if INSTALLER_VERIFY
   if(VerifyDesktop!=null)return VerifyDesktop;
#endif
   return Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory);
  }
  internal static string ShortcutName(string mod){
   if(mod==null||!System.Text.RegularExpressions.Regex.IsMatch(mod,"^[a-zA-Z0-9_-]+$"))throw new IOException("Invalid shortcut mod name.");
   return mod.Equals("bf2",StringComparison.OrdinalIgnoreCase)?"Battlefield 2 VR.lnk":"Battlefield 2 "+(mod.Equals("DZB2",StringComparison.OrdinalIgnoreCase)?"DZB2":mod)+" VR.lnk";
  }
  static void MakeShortcut(string file,string folder,string mod,bool steam){
   Type type=Type.GetTypeFromProgID("WScript.Shell");if(type==null)throw new IOException("Windows shortcut service is unavailable. Install with the shortcut checkbox cleared.");
   object shell=Activator.CreateInstance(type),link=null;
   try{link=type.InvokeMember("CreateShortcut",BindingFlags.InvokeMethod,null,shell,new object[]{file});Type t=link.GetType();
    bool dz=mod.Equals("DZB2",StringComparison.OrdinalIgnoreCase);string target=Path.Combine(folder,dz?"BF2-VR-DZB2.exe":"BF2-VR.exe"),args=dz?"":"+menu 1 +modPath mods/"+mod+" +restart";
    if(steam&&!dz){using(var k=Microsoft.Win32.Registry.CurrentUser.OpenSubKey(@"Software\Valve\Steam")){target=k==null?null:k.GetValue("SteamExe") as string;}if(target==null||!File.Exists(target))throw new IOException("Steam.exe was not found. Open Steam, or install with the desktop shortcut checkbox cleared and launch from your Steam library.");args="-applaunch 24860 "+args;}
    foreach(var p in new Dictionary<string,string>{{"TargetPath",target},{"WorkingDirectory",folder},{"Arguments",args},{"Description","Battlefield 2 VR — OpenXR"}})t.InvokeMember(p.Key,BindingFlags.SetProperty,null,link,new object[]{p.Value});
    t.InvokeMember("Save",BindingFlags.InvokeMethod,null,link,null);
   }finally{if(link!=null)System.Runtime.InteropServices.Marshal.FinalReleaseComObject(link);System.Runtime.InteropServices.Marshal.FinalReleaseComObject(shell);}
  }
  static void RemoveStage(string stage){if(!Directory.Exists(stage))return;RejectLinks(stage);foreach(string f in Directory.GetFiles(stage)){RejectLinks(f);File.Delete(f);}Directory.Delete(stage,false);}
  public void Uninstall(string folder){using(var gate=new MaintenanceGate(folder)){Closed();folder=Full(folder);string dir=Path.Combine(folder,StateFolder);RejectLinks(dir);var state=Json().Deserialize<InstallState>(File.ReadAllText(Path.Combine(dir,"install.json")));ValidateState(dir,state,folder);Restore(dir,state,true);}}
  static void ValidateState(string dir,InstallState s,string folder){
   if(s==null || s.Game!=folder || s.Files==null)throw new IOException("Invalid installation journal.");
   if(s.PreviousState!=null&&!System.Text.RegularExpressions.Regex.IsMatch(s.PreviousState,@"^\.bf2-vr-history-[0-9a-f]{32}$"))throw new IOException("Invalid previous installation path.");
   var skyFolders=new HashSet<string>(SkyFolders(folder),StringComparer.OrdinalIgnoreCase);
   foreach(string skyDir in s.SkyDirectories??new List<string>()){
    if(!skyFolders.Contains(Full(skyDir)))throw new IOException("Invalid sky directory in restore journal.");
    RejectLinks(skyDir);
   }
   var allowed=new HashSet<string>(GameFiles.Concat(MapAtmospheres.SpecialForces.Select(MapAtmospheres.SkyFile)).Select(n=>Full(Path.Combine(folder,n))),StringComparer.OrdinalIgnoreCase);
   allowed.Add(Full(Path.Combine(DesktopDirectory(),"Battlefield 2 VR.lnk")));
   if(s.ShortcutMod!=null)allowed.Add(Full(Path.Combine(DesktopDirectory(),ShortcutName(s.ShortcutMod))));
   if(s.Profile!=null){string profiles=Full(DocumentsProfiles())+Path.DirectorySeparatorChar;
    // A separately compiled verification harness may use isolated profiles; production cannot.
    bool valid=Full(s.Profile).StartsWith(profiles,StringComparison.OrdinalIgnoreCase);
#if INSTALLER_VERIFY
    valid=true;
#endif
    if(!valid)throw new IOException("Journal profile is outside the BF2 Documents profile folder.");
    allowed.Add(Full(Path.Combine(s.Profile,"Controls.con")));
   }
   if(s.Files.Count>allowed.Count)throw new IOException("Invalid installation journal.");
   var seen=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
   foreach(var f in s.Files){if(!allowed.Contains(Full(f.Target)) || !seen.Add(Full(f.Target)))throw new IOException("Unsafe or duplicate path in installation journal.");RejectLinks(f.Target);
    if(f.Backup!=null){if(!System.Text.RegularExpressions.Regex.IsMatch(f.Backup,"^[0-9]{3}\\.bak$"))throw new IOException("Invalid backup path.");string b=Path.Combine(dir,"backup",f.Backup);RejectLinks(b);if(!File.Exists(b)||HashFile(b)!=f.OriginalHash)throw new IOException("Backup missing or changed; restore stopped: "+f.Target);}
   }
  }
  void Restore(string dir,InstallState s,bool protectChanges){
   ValidateState(dir,s,Full(s.Game));var conflicts=new List<string>();
   foreach(var f in s.Files.AsEnumerable().Reverse()){
    // A crash before the copy leaves the original in place: that is already restored.
    string current=File.Exists(f.Target)?HashFile(f.Target):null;
    if(f.OriginalHash!=null && current==f.OriginalHash)continue;
    if(current!=null && current!=f.InstalledHash){conflicts.Add(f.Target);continue;}
    if(f.Backup!=null)File.Copy(Path.Combine(dir,"backup",f.Backup),f.Target,true);else if(File.Exists(f.Target))File.Delete(f.Target);
    Log("Restored "+Path.GetFileName(f.Target));
   }
   if(conflicts.Count>0)throw new IOException("Files edited after installation were preserved, along with their backups. Restore the desired versions manually from "+dir+". Conflicts: "+String.Join(", ",conflicts));
   foreach(string skyDir in (s.SkyDirectories??new List<string>()).AsEnumerable().Reverse()){
    if(Directory.Exists(skyDir)&&!Directory.EnumerateFileSystemEntries(skyDir).Any())Directory.Delete(skyDir,false);
   }
   RemoveStage(Path.Combine(dir,"stage"));foreach(var f in s.Files)if(f.Backup!=null)File.Delete(Path.Combine(dir,"backup",f.Backup));Directory.Delete(Path.Combine(dir,"backup"),false);
   foreach(string name in new[]{"install.json","install.json.tmp"}){string p=Path.Combine(dir,name);if(File.Exists(p))File.Delete(p);}Directory.Delete(dir,false);
   if(s.PreviousState!=null){string old=Path.Combine(s.Game,s.PreviousState);RejectLinks(old);if(Directory.Exists(old))Directory.Move(old,dir);else throw new IOException("Previous installation journal is missing: "+old);}
   Log("Restoration complete. Original BF2.exe was never changed.");
  }
 }
}
