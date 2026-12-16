using System;
using System.IO;
using System.Linq;
using System.Drawing;
using System.Windows.Forms;
using System.Threading.Tasks;
using Microsoft.Win32;
using System.Diagnostics;

namespace BF2VR {
 public sealed class SetupForm:Form {
  string lastGameFolder;
  internal string SelectedGameFolder {
   get { return folder.Text; }
   set { folder.Text=value??""; RememberGameFolder(); RefreshMods(); }
  }
  internal void RememberGameFolder() {
   string path=folder.Text.Trim();
   if(!ValidGameFolder(path)||SameFolder(path,lastGameFolder))return;
   try{path=Path.GetFullPath(path);using(var key=Registry.CurrentUser.CreateSubKey(PreferencesKey))key.SetValue("GameFolder",path);
    lastGameFolder=path;
   }catch(Exception e){Append("Could not remember the game folder: "+e.Message);}
  }
  internal bool OperationBusy { get { return busy; } }
  internal static string PreferencesKey=@"Software\BF2-VR";
  TextBox folder=new TextBox(), log=new TextBox();ComboBox profile=new ComboBox(),mod=new ComboBox(),resolution=new ComboBox();
  CheckBox bindings=new CheckBox(),shortcut=new CheckBox(),ready=new CheckBox(),steam=new CheckBox();Button install=new Button(),remove=new Button(),browse=new Button();
  Label status=new Label();bool busy;
  public SetupForm(){
   Text="BF2-VR Setup - r194 Time of Day live preview";ClientSize=new Size(730,780);MinimumSize=Size;StartPosition=FormStartPosition.CenterScreen;Font=new Font("Segoe UI",10);AutoScaleMode=AutoScaleMode.Dpi;
   var title=new Label{Text="Battlefield 2 VR - r194 Time of Day",Font=new Font("Segoe UI",20,FontStyle.Bold),AutoSize=true,Location=new Point(20,15)};Controls.Add(title);
   AddText("1. Patch BF2 to 1.5 and play a map successfully flat-screen first.\n2. Connect your headset and select its OpenXR runtime.\n3. Close BF2, select the game folder and your profile, then install.",20,65,690,70);
   AddText("Battlefield 2 folder (contains BF2.exe)",20,143,600,25);folder.SetBounds(20,171,595,28);Controls.Add(folder);browse.Text="Browse…";browse.SetBounds(625,169,85,30);Controls.Add(browse);
   browse.Click+=delegate{using(var d=new FolderBrowserDialog{Description="Choose the Battlefield 2 game folder",SelectedPath=folder.Text})if(d.ShowDialog()==DialogResult.OK){SelectedGameFolder=d.SelectedPath;}};
   AddText("BF2 profile for controller bindings",20,210,310,25);profile.SetBounds(20,238,310,30);profile.DropDownStyle=ComboBoxStyle.DropDownList;Controls.Add(profile);
   foreach(string p in InstallEngine.Profiles())profile.Items.Add(Path.GetFileName(p));if(profile.Items.Count>0)profile.SelectedIndex=0;
   AddText("Additional shortcut (installed mods)",365,210,340,25);mod.SetBounds(365,238,345,30);mod.DropDownStyle=ComboBoxStyle.DropDownList;Controls.Add(mod);
   bindings.Text="Apply recommended controller bindings (backs up Controls.con)";bindings.Checked=profile.Items.Count>0;bindings.SetBounds(20,281,690,27);Controls.Add(bindings);
   shortcut.Text="Create desktop shortcuts for Battlefield 2 VR and the selected mod (optional)";shortcut.Checked=true;shortcut.SetBounds(20,312,690,27);Controls.Add(shortcut);
   ready.Text="My game is patched to 1.5 and I have played a map flat-screen successfully.";ready.SetBounds(20,347,690,28);Controls.Add(ready);
   AddText("VR render resolution",20,382,690,25);resolution.SetBounds(20,410,690,28);resolution.DropDownStyle=ComboBoxStyle.DropDownList;resolution.Items.AddRange(ResolutionChoice.Labels);resolution.SelectedIndex=0;Controls.Add(resolution);
   steam.Text="Steam edition: optional original-executable loader (see guide)";steam.SetBounds(20,445,690,28);Controls.Add(steam);
   AddText("Open Vehicles in your VR menu and select This Vehicle's Camera.\nAdjust the view live, then use Apply & Save to keep it for that seat.",20,482,690,48);
   install.Text="Install / Update BF2-VR";install.SetBounds(20,544,190,36);install.Enabled=false;Controls.Add(install);
   remove.Text="Restore previous";remove.SetBounds(220,544,180,36);Controls.Add(remove);
   var help=new LinkLabel{Text="Setup guide",AutoSize=true,Location=new Point(410,552)};Controls.Add(help);help.LinkClicked+=delegate{ShowGuide();};
   var report=new LinkLabel{Text="Compatibility report",AutoSize=true,Location=new Point(510,552)};Controls.Add(report);report.LinkClicked+=delegate{SaveReport();};
   ready.CheckedChanged+=delegate{install.Enabled=ready.Checked&&!busy;};
   install.Click+=async delegate{await Run(false);};remove.Click+=async delegate{if(MessageBox.Show(this,"Restore the files backed up by BF2-VR Setup in the selected game folder? Files changed since installation will be preserved.","Remove BF2-VR",MessageBoxButtons.YesNo,MessageBoxIcon.Question)==DialogResult.Yes)await Run(true);};
   log.SetBounds(20,595,690,145);log.Multiline=true;log.ReadOnly=true;log.ScrollBars=ScrollBars.Vertical;log.Anchor=AnchorStyles.Left|AnchorStyles.Right|AnchorStyles.Top|AnchorStyles.Bottom;Controls.Add(log);
   status.SetBounds(20,750,690,22);status.Text="OpenXR · no mandatory SteamVR · Windows 10/11";status.Anchor=AnchorStyles.Bottom|AnchorStyles.Left;Controls.Add(status);
   folder.Leave+=delegate{RememberGameFolder();RefreshMods();};FormClosing+=delegate(object sender,FormClosingEventArgs e){if(busy){e.Cancel=true;MessageBox.Show(this,"Please wait for installation or restoration to finish.");}};
   folder.Text=FindGame();lastGameFolder=folder.Text;RefreshMods();LoadSelections();if(File.Exists(Path.Combine(folder.Text,"RFX.dll")))bindings.Checked=false;Append("Saved installation details are filled in when available. Keep Setup to restore the previous build later.");
  }
  void AddText(string text,int x,int y,int w,int h){Controls.Add(new Label{Text=text,Location=new Point(x,y),Size=new Size(w,h)});}
  void Append(string text){if(InvokeRequired){Invoke(new Action<string>(Append),text);return;}log.AppendText(text+Environment.NewLine);}
  void RefreshMods(){string previous=mod.Text;mod.Items.Clear();string d=Path.Combine(folder.Text,"mods");if(Directory.Exists(d))foreach(string p in Directory.GetDirectories(d))if(File.Exists(Path.Combine(p,"init.con"))&&Path.GetFileName(p).IndexOf("survival",StringComparison.OrdinalIgnoreCase)<0)mod.Items.Add(Path.GetFileName(p));if(mod.Items.Contains(previous))mod.SelectedItem=previous;else if(mod.Items.Contains("bf2"))mod.SelectedItem="bf2";else if(mod.Items.Count>0)mod.SelectedIndex=0;}
  static bool ValidGameFolder(string path){try{return !String.IsNullOrWhiteSpace(path)&&File.Exists(Path.Combine(path,"BF2.exe"));}catch{return false;}}
  static bool SameFolder(string a,string b){try{return String.Equals(Path.GetFullPath(a).TrimEnd('\\'),Path.GetFullPath(b).TrimEnd('\\'),StringComparison.OrdinalIgnoreCase);}catch{return false;}}
  static string FindGame(){
   try{using(var key=Registry.CurrentUser.OpenSubKey(PreferencesKey)){if(key!=null)foreach(string name in new[]{"GameFolder","SetupFolder","LauncherModFolder"}){var saved=key.GetValue(name) as string;if(ValidGameFolder(saved))return Path.GetFullPath(saved);}}}catch{}
   foreach(var view in new[]{RegistryView.Registry32,RegistryView.Registry64})try{using(var hive=RegistryKey.OpenBaseKey(RegistryHive.LocalMachine,view))foreach(string k in new[]{@"SOFTWARE\EA Games\Battlefield 2",@"SOFTWARE\Electronic Arts\EA Games\Battlefield 2"})using(var key=hive.OpenSubKey(k)){var p=key==null?null:key.GetValue("InstallDir") as string;if(ValidGameFolder(p))return p;}}catch{}
   string beside=AppDomain.CurrentDomain.BaseDirectory;return ValidGameFolder(beside)?beside:"";
  }
  static void SelectSaved(ComboBox box,string value){foreach(var item in box.Items)if(String.Equals(item.ToString(),value,StringComparison.OrdinalIgnoreCase)){box.SelectedItem=item;return;}}
  void LoadSelections(){
   if(!ValidGameFolder(folder.Text))return;
   // An existing installer record means this directory passed setup before.
   ready.Checked=File.Exists(Path.Combine(folder.Text,".bf2-vr","install.json"));
   try{using(var key=Registry.CurrentUser.OpenSubKey(PreferencesKey)){
    if(key==null||!SameFolder(folder.Text,key.GetValue("SetupFolder") as string))return;
    SelectSaved(profile,key.GetValue("SetupProfile") as string);SelectSaved(mod,key.GetValue("SetupMod") as string);
    int index;if(Int32.TryParse(Convert.ToString(key.GetValue("SetupResolution")),out index)&&index>=0&&index<resolution.Items.Count)resolution.SelectedIndex=index;
    shortcut.Checked=Convert.ToString(key.GetValue("SetupShortcut","1"))=="1";
    steam.Checked=Convert.ToString(key.GetValue("SetupSteam","0"))=="1";
   }}catch(Exception e){Append("Could not read saved setup selections: "+e.Message);}
  }
  void SaveSelections(){
   try{using(var key=Registry.CurrentUser.CreateSubKey(PreferencesKey)){
    key.SetValue("GameFolder",folder.Text.Trim());key.SetValue("SetupFolder",folder.Text.Trim());
    key.SetValue("SetupProfile",profile.Text);key.SetValue("SetupMod",mod.Text);
    key.SetValue("SetupResolution",resolution.SelectedIndex);key.SetValue("SetupShortcut",shortcut.Checked?1:0);key.SetValue("SetupSteam",steam.Checked?1:0);
   }}catch(Exception e){Append("Installed; could not remember setup selections: "+e.Message);}
  }
  static string MissingDependencies(string game){var absent=new System.Collections.Generic.List<string>();foreach(string name in new[]{"d3dx9_43.dll","MSVCP140.dll","VCRUNTIME140.dll","MSVCP71.dll","MSVCR71.dll"})if(!File.Exists(Path.Combine(game,name))&&!File.Exists(Path.Combine(Environment.SystemDirectory,name)))absent.Add(name);return String.Join(", ",absent);}
  async Task Run(bool uninstall){string g=folder.Text.Trim();if(!Directory.Exists(g)){MessageBox.Show(this,"Choose an existing Battlefield 2 folder.");return;}
   string p=bindings.Checked&&profile.SelectedItem!=null?Path.Combine(InstallEngine.DocumentsProfiles(),profile.Text):null;
   if(!uninstall&&bindings.Checked&&p==null){MessageBox.Show(this,"Run BF2 flat-screen and create a local profile first, then reopen Setup.");return;}
   if(!uninstall){string missing=MissingDependencies(g);if(missing!=""){MessageBox.Show(this,"Required 32-bit runtime DLLs were not found: "+missing+"\n\nInstall Microsoft's Visual C++ x86 redistributable and DirectX June 2010 runtime as described in the guide. If BF2 itself is missing MSVCP71/MSVCR71, repair your game installation first.","Prerequisites missing");ShowGuide();return;}}
   string selectedMod=mod.Text;bool makeShortcut=shortcut.Checked;int mode=ResolutionChoice.Mode(resolution.SelectedIndex);bool originalSteam=steam.Checked;busy=true;install.Enabled=remove.Enabled=browse.Enabled=folder.Enabled=profile.Enabled=mod.Enabled=bindings.Enabled=shortcut.Enabled=ready.Enabled=resolution.Enabled=steam.Enabled=false;
   try{await Task.Run(delegate{var engine=new InstallEngine{Log=Append};if(uninstall)engine.Uninstall(g);else engine.Install(g,p,makeShortcut,selectedMod,mode,originalSteam);});if(!uninstall)SaveSelections();MessageBox.Show(this,uninstall?"BF2-VR removed and previous files restored.":"BF2-VR installed.\n\nConnect your headset, then launch Battlefield 2 VR. Tap both stick clicks to recenter. Hold both to open VR settings.","BF2-VR");}
   catch(Exception e){Append(e.Message);string advice=e is UnauthorizedAccessException?"\n\nAccess was denied. Close the game and rerun Setup as administrator for a protected game folder.":"";MessageBox.Show(this,e.Message+advice+"\n\nKeep .bf2-vr if it exists; it contains your backups.","Setup stopped",MessageBoxButtons.OK,MessageBoxIcon.Warning);}
   finally{busy=false;remove.Enabled=browse.Enabled=folder.Enabled=profile.Enabled=mod.Enabled=bindings.Enabled=shortcut.Enabled=ready.Enabled=resolution.Enabled=steam.Enabled=true;install.Enabled=ready.Checked;try{File.WriteAllText(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"BF2-VR-Setup.log"),log.Text);}catch{}}
  }
  void SaveReport(){
   if(busy)return;
   if(!Directory.Exists(folder.Text.Trim())){MessageBox.Show(this,"Choose the installed Battlefield 2 folder first.");return;}
   using(var save=new SaveFileDialog{Title="Save BF2-VR compatibility report",FileName="BF2-VR-Compatibility.txt",Filter="Text report (*.txt)|*.txt",DefaultExt="txt",AddExtension=true}){
    if(save.ShowDialog(this)!=DialogResult.OK)return;
    if(!String.Equals(Path.GetExtension(save.FileName),".txt",StringComparison.OrdinalIgnoreCase)){MessageBox.Show(this,"Save the report as a .txt file.");return;}
    try{File.WriteAllText(save.FileName,PeImage.CompatibilityReport(folder.Text.Trim()),System.Text.Encoding.UTF8);Append("Compatibility report saved: "+save.FileName);}
    catch(Exception e){MessageBox.Show(this,"Could not save report: "+e.Message);}
   }
  }
  void ShowGuide(){using(var s=System.Reflection.Assembly.GetExecutingAssembly().GetManifestResourceStream("payload.BF2-VR-README.txt"))using(var r=new StreamReader(s)){var f=new Form{Text="BF2-VR installation and controls",Size=new Size(850,700),StartPosition=FormStartPosition.CenterParent};var text=new RichTextBox{ReadOnly=true,DetectUrls=true,Dock=DockStyle.Fill,Font=new Font("Consolas",10),Text=r.ReadToEnd()};text.LinkClicked+=delegate(object sender,LinkClickedEventArgs e){Uri uri;if(Uri.TryCreate(e.LinkText,UriKind.Absolute,out uri)&&(uri.Scheme=="https"||uri.Scheme=="http"))Process.Start(new ProcessStartInfo(uri.AbsoluteUri){UseShellExecute=true});};f.Controls.Add(text);f.Shown+=delegate{text.Select(0,0);};f.ShowDialog(this);}}
 }
 static class Program{[STAThread]static void Main(){Application.EnableVisualStyles();Application.SetCompatibleTextRenderingDefault(false);Application.Run(new SetupForm());}}
}
