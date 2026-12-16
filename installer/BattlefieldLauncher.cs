using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading.Tasks;
using System.Windows.Forms;
using Microsoft.Win32;

namespace BF2VR {
    internal static class LauncherProgram {
        [STAThread] static void Main() {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new BattlefieldLauncher());
        }
    }

    internal static class Campaigns {
        internal static string[] Find(string folder) {
            if (String.IsNullOrWhiteSpace(folder)) return new string[0];
            string mods = Path.Combine(folder, "mods");
            if (!Directory.Exists(mods)) return new string[0];
            try {
                return Directory.GetDirectories(mods)
                    .Where(dir => File.Exists(Path.Combine(dir, "init.con")))
                    .Select(Path.GetFileName)
#if LIVE_SCALE
                    .Where(id => !String.Equals(id,"bf2_toy_soldiers",StringComparison.OrdinalIgnoreCase))
#endif
                    .OrderBy(id => !id.Equals("bf2", StringComparison.OrdinalIgnoreCase))
                    .ThenBy(id => id, StringComparer.OrdinalIgnoreCase).ToArray();
            } catch (UnauthorizedAccessException) { return new string[0]; }
              catch (IOException) { return new string[0]; }
        }

        internal static string Label(string id) {
#if TOY_SOLDIERS
            if(String.Equals(id,"bf2_toy_soldiers",StringComparison.OrdinalIgnoreCase))return "Toy Soldiers";
#endif
            if (String.Equals(id,"bf2",StringComparison.OrdinalIgnoreCase)) return "Battlefield 2";
            if (String.Equals(id,"xpack",StringComparison.OrdinalIgnoreCase)) return "Battlefield 2: Special Forces";
            return id;
        }

        [DllImport("kernel32.dll", CharSet=CharSet.Unicode)]
        static extern uint GetPrivateProfileString(string section, string key, string fallback, StringBuilder result, uint size, string filename);

        internal static ProcessStartInfo Resolve(string folder, string selection) {
            if (String.IsNullOrWhiteSpace(folder)) throw new IOException("Choose your Battlefield 2 folder in Setup.");
            folder = Path.GetFullPath(folder);
            string id = Find(folder).FirstOrDefault(x => String.Equals(x,selection,StringComparison.OrdinalIgnoreCase));
            if (id == null) throw new IOException("This game is no longer installed. Select another game on Main.");
            if (!File.Exists(Path.Combine(folder,"RFX.dll"))) throw new IOException("Install Battlefield 2 VR from Setup first.");
            if (id.Equals("DZB2",StringComparison.OrdinalIgnoreCase)) {
                string helper=Path.Combine(folder,"BF2-VR-DZB2.exe");
                if (!File.Exists(helper)) throw new IOException("Install the matching DZB2 helper from Setup first.");
                return new ProcessStartInfo(helper) { WorkingDirectory=folder, UseShellExecute=false };
            }
            string target = Path.Combine(folder, "BF2-VR.exe");
            // Source is an enumerated directory basename. Windows forbids quotes in filenames.
            string modArg = "mods/" + id;
            if (modArg.Any(Char.IsWhiteSpace)) modArg = "\"" + modArg + "\"";
            string args = "+menu 1 +modPath " + modArg + " +restart";
            StringBuilder value = new StringBuilder(32);
            GetPrivateProfileString("graphics","steam_launch","0",value,32,Path.Combine(folder,"vr_stereo.ini"));
            decimal steam;
            if (Decimal.TryParse(value.ToString(),NumberStyles.Float,CultureInfo.InvariantCulture,out steam) && steam == 1) {
                if (!File.Exists(Path.Combine(folder,"dinput8.dll"))) throw new IOException("Select the Steam loader in Setup first.");
                target = Registry.GetValue(@"HKEY_CURRENT_USER\Software\Valve\Steam","SteamExe",null) as string;
                args = "-applaunch 24860 " + args;
            }
            if (String.IsNullOrEmpty(target) || !File.Exists(target)) throw new IOException("The game launcher could not be found. Check your game folder and install options in Setup.");
            return new ProcessStartInfo(target,args) { WorkingDirectory=folder, UseShellExecute=false };
        }

        internal static void Start(string folder, string id) {
            ProcessStartInfo info=Resolve(folder,id);
            foreach (string name in new[]{"BF2","BF2-VR"}) {
                var running=Process.GetProcessesByName(name);
                foreach(var process in running) process.Dispose();
                if (running.Length>0) throw new IOException("Exit Battlefield 2 before launching another game.");
            }
            File.WriteAllText(Path.Combine(folder,"bf2_vr_launch.log"),DateTime.Now.ToString("s")+Environment.NewLine+
                "Launch: "+Path.GetFileName(info.FileName)+Environment.NewLine+info.Arguments+Environment.NewLine);
            using (Process process=Process.Start(info)) { }
        }
    }

    internal static class FieldColors {
        internal static readonly Color Frame=Color.FromArgb(23,24,21), Panel=Color.FromArgb(40,42,35),
            Well=Color.FromArgb(27,29,25), Edge=Color.FromArgb(95,93,72), Gold=Color.FromArgb(230,184,63),
            Paper=Color.FromArgb(239,236,216), Muted=Color.FromArgb(197,195,169);
        internal static Button Button(string caption,bool primary) {
            var button=new Button {Text=caption,AutoSize=false,FlatStyle=FlatStyle.Flat,
                BackColor=primary?Gold:Well,ForeColor=primary?Frame:Paper,
                Font=new Font("Segoe UI",10,primary?FontStyle.Bold:FontStyle.Regular),UseVisualStyleBackColor=false,Cursor=Cursors.Hand};
            button.FlatAppearance.BorderSize=primary?0:1;
            button.FlatAppearance.BorderColor=Edge;
            return button;
        }
    }

    internal sealed class BattlefieldHero : Panel {
        readonly Image background;
        internal BattlefieldHero() {
            DoubleBuffered=true;
            using(var stream=Assembly.GetExecutingAssembly().GetManifestResourceStream("launcher.artwork.png"))
            using(var image=Image.FromStream(stream)) background=new Bitmap(image);
        }
        protected override void Dispose(bool disposing) { if(disposing)background.Dispose(); base.Dispose(disposing); }
        protected override void OnPaintBackground(PaintEventArgs args) {
            var g=args.Graphics;
            var bounds=ClientRectangle;
            if(bounds.Width<2||bounds.Height<2)return;
            g.InterpolationMode=InterpolationMode.HighQualityBicubic;
            float scale=Math.Max(bounds.Width/(float)background.Width,bounds.Height/(float)background.Height);
            float width=scale*background.Width,height=scale*background.Height;
            g.DrawImage(background,(bounds.Width-width)*.70f,(bounds.Height-height)*.48f,width,height);
            using(var shade=new LinearGradientBrush(bounds,Color.FromArgb(193,14,18,15),Color.FromArgb(8,14,18,15),0f))
                g.FillRectangle(shade,bounds);
            using(var shade=new LinearGradientBrush(bounds,Color.Transparent,Color.FromArgb(150,14,17,15),90f))
                g.FillRectangle(shade,bounds);
            int x=Math.Max(30,bounds.Width/26), y=Math.Max(30,bounds.Height/11);
            float cap=Math.Min(91f,Math.Max(48f,bounds.Width*.064f));
            g.TextRenderingHint=System.Drawing.Text.TextRenderingHint.AntiAliasGridFit;
            using(var title=new Font("Impact",cap,FontStyle.Regular,GraphicsUnit.Pixel))
            using(var vr=new Font("Arial",cap*.49f,FontStyle.Bold,GraphicsUnit.Pixel))
            using(var white=new SolidBrush(FieldColors.Paper))
            using(var amber=new SolidBrush(FieldColors.Gold)) {
                g.DrawString("BATTLEFIELD 2",title,white,x-3,y,StringFormat.GenericTypographic);
                float line=y+title.GetHeight(g);
                g.DrawString("VR",vr,amber,x,line,StringFormat.GenericTypographic);
                g.FillRectangle(amber,x,line+vr.GetHeight(g)+12,Math.Min(205,bounds.Width/5),2);
            }
            using(var pen=new Pen(FieldColors.Edge))g.DrawRectangle(pen,0,0,bounds.Width-1,bounds.Height-1);
        }
    }

    internal sealed class BattlefieldLauncher : Form {
        readonly Panel host=new Panel(), setupPage=new Panel(), questPage=new Panel();
        readonly BattlefieldHero hero=new BattlefieldHero();
        readonly SetupForm setup=new SetupForm();
        readonly ComboBox games=new ComboBox();
        readonly Button play=FieldColors.Button("▷   LAUNCH GAME",true);
#if TOY_SOLDIERS
        readonly Button toySettings=FieldColors.Button("Toy Soldiers settings",false);
#endif
        readonly Label gameLabel=new Label(),playStatus=new Label();
#if !PCVR_ONLY
        readonly Button install=FieldColors.Button("Install on Quest",true),probe=FieldColors.Button("Check USB connection",false);
        readonly Label questFolder=new Label(),questStatus=new Label();
        readonly TextBox questLog=new TextBox();
#endif
        readonly Button[] nav=new Button[3];
        int current=-1;
        bool working { get; set; }
        bool refreshing;
        string preferred="",preferredFolder="";
        internal BattlefieldLauncher() {
            Text="Battlefield 2 VR"; StartPosition=FormStartPosition.CenterScreen;
            AutoScaleMode=AutoScaleMode.Dpi; Font=new Font("Segoe UI",10);
            BackColor=FieldColors.Frame; ForeColor=FieldColors.Paper;
            ClientSize=new Size(1200,720); MinimumSize=new Size(780,540);
            var outer=new TableLayoutPanel { Dock=DockStyle.Fill,ColumnCount=1,RowCount=2,Padding=new Padding(16,0,16,14) };
            outer.ColumnStyles.Add(new ColumnStyle(SizeType.Percent,100));
            outer.RowStyles.Add(new RowStyle(SizeType.Absolute,73));outer.RowStyles.Add(new RowStyle(SizeType.Percent,100));
            var bar=new FlowLayoutPanel {Dock=DockStyle.Fill,WrapContents=false,Padding=new Padding(0,12,0,0)};
            string[] names={"MAIN","SETUP","STANDALONE"};
            for(int i=0;i<names.Length;i++){
                int index=i;var tab=FieldColors.Button(names[i],false);nav[i]=tab;
                tab.Size=new Size(i==2?150:116,43);tab.Margin=new Padding(0,2,8,0);tab.FlatAppearance.BorderSize=0;
                tab.Click+=delegate{SelectPage(index);};bar.Controls.Add(tab);
            }
            outer.Controls.Add(bar,0,0);host.Dock=DockStyle.Fill;outer.Controls.Add(host,0,1);Controls.Add(outer);
            SetupMain();SetupDesktop();SetupQuest();
            foreach(var page in new Panel[]{hero,setupPage,questPage}){page.Dock=DockStyle.Fill;host.Controls.Add(page);}
            Activated+=delegate{if(current==0) RefreshGames();};
            FormClosing+=delegate(object sender,FormClosingEventArgs e){if(working||setup.OperationBusy){e.Cancel=true;MessageBox.Show(this,"Wait for the installation or connection check to finish.","Battlefield 2 VR");}else setup.RememberGameFolder();};
            try {
                using(var key=Registry.CurrentUser.OpenSubKey(SetupForm.PreferencesKey)) if(key!=null){
                    preferred=Convert.ToString(key.GetValue("LauncherMod",""));preferredFolder=Convert.ToString(key.GetValue("LauncherModFolder",""));
                }
            } catch(System.Security.SecurityException) { }
            SelectPage(0);
        }

        void SetupMain() {
            gameLabel.Text="GAME / MOD";gameLabel.ForeColor=FieldColors.Muted;
            gameLabel.BackColor=Color.Transparent;gameLabel.AutoSize=true;
            games.DropDownStyle=ComboBoxStyle.DropDownList;games.FlatStyle=FlatStyle.Flat;
            games.BackColor=FieldColors.Well;games.ForeColor=FieldColors.Paper;games.AccessibleName="Game or installed PCVR mod";
            games.FormattingEnabled=true; games.Format+=delegate(object s,ListControlConvertEventArgs e){e.Value=Campaigns.Label(Convert.ToString(e.ListItem));};
            games.DropDown+=delegate{RefreshGames();};
            games.SelectionChangeCommitted+=delegate{if(!refreshing){RememberSelection();UpdatePlayState();}};
            play.Font=new Font("Segoe UI",14,FontStyle.Bold);
            play.Click+=delegate{
                if(!ReadyForPlay()){SelectPage(1);return;}
#if LIVE_SCALE
                if(!CurrentRuntime()){SelectPage(1);return;}
#endif
                try {RememberSelection();Campaigns.Start(setup.SelectedGameFolder,Convert.ToString(games.SelectedItem));playStatus.Text="Launch requested.";}
                catch(Exception e){playStatus.Text=e.Message;}
            };
            playStatus.ForeColor=FieldColors.Paper;playStatus.BackColor=Color.Transparent;playStatus.AutoEllipsis=true;
            hero.Controls.AddRange(new Control[]{gameLabel,games,play,playStatus});
#if TOY_SOLDIERS
            hero.Controls.Add(toySettings);
            toySettings.Click+=delegate{
                if(!Directory.Exists(setup.SelectedGameFolder)){SelectPage(1);return;}
                try{ToyConfigurator.Open(setup.SelectedGameFolder);}
                catch(Exception e){playStatus.Text=e.Message;}
            };
#endif
            hero.Resize+=delegate{LayoutHero();};
        }
        void LayoutHero(){
            int x=Math.Max(30,hero.Width/26), bottom=hero.ClientSize.Height-13;
            playStatus.SetBounds(x,bottom-30,Math.Max(180,hero.Width-x-20),24);
            play.SetBounds(x,bottom-101,270,58);
            games.SetBounds(x,bottom-151,270,games.PreferredHeight);
#if TOY_SOLDIERS
            toySettings.SetBounds(x+286,bottom-154,176,34);
#endif
            gameLabel.Location=new Point(x,bottom-174);
        }
#if LIVE_SCALE
        string checkedRuntimePath;
        DateTime checkedRuntimeStamp;
        long checkedRuntimeLength;
        bool matchingRuntime;
        bool CurrentRuntime(){
            try{
                var file=new FileInfo(Path.Combine(setup.SelectedGameFolder,"RFX.dll"));
                if(!file.Exists)return false;
                if(file.FullName!=checkedRuntimePath||file.LastWriteTimeUtc!=checkedRuntimeStamp||file.Length!=checkedRuntimeLength){
                    matchingRuntime=new PeImage(File.ReadAllBytes(file.FullName)).TextHash()==RuntimeBuildInfo.Code;
                    checkedRuntimePath=file.FullName;checkedRuntimeStamp=file.LastWriteTimeUtc;checkedRuntimeLength=file.Length;
                }
                return matchingRuntime;
            }catch(IOException){return false;}catch(UnauthorizedAccessException){return false;}catch(InvalidDataException){return false;}catch(ArgumentException){return false;}
        }
#endif
        bool ReadyForPlay(){string dir=setup.SelectedGameFolder;return !String.IsNullOrWhiteSpace(dir)&&File.Exists(Path.Combine(dir,"RFX.dll"))&&games.SelectedIndex>=0;}
        void RememberSelection(){
            if(games.SelectedIndex<0)return;
            preferred=Convert.ToString(games.SelectedItem);preferredFolder=setup.SelectedGameFolder;
            try{using(var key=Registry.CurrentUser.CreateSubKey(SetupForm.PreferencesKey)){
                key.SetValue("LauncherMod",preferred);key.SetValue("LauncherModFolder",preferredFolder);
            }}catch(UnauthorizedAccessException){}catch(System.Security.SecurityException){}
        }
        internal void RefreshGames(){
            string dir=setup.SelectedGameFolder??"";
            string[] ids=Campaigns.Find(dir);
            string saved=String.Equals(preferredFolder,dir,StringComparison.OrdinalIgnoreCase)?preferred:"bf2";
            refreshing=true;
            try {
                if(!games.Items.Cast<string>().SequenceEqual(ids,StringComparer.OrdinalIgnoreCase)){
                    games.BeginUpdate();try{games.Items.Clear();games.Items.AddRange(ids);}finally{games.EndUpdate();}
                }
                int index=Array.FindIndex(ids,id=>String.Equals(id,saved,StringComparison.OrdinalIgnoreCase));
                games.SelectedIndex=index>=0?index:ids.Length==0?-1:0;
            }finally{refreshing=false;}
            UpdatePlayState();
        }
        void UpdatePlayState(){
            bool ready=ReadyForPlay();
            bool missingHelper=ready && String.Equals(Convert.ToString(games.SelectedItem),"DZB2",StringComparison.OrdinalIgnoreCase)
                && !File.Exists(Path.Combine(setup.SelectedGameFolder,"BF2-VR-DZB2.exe"));
            play.Enabled=!missingHelper;
            play.Text=ready?"▷   LAUNCH GAME":"OPEN SETUP";
#if LIVE_SCALE
            if(ready&&!CurrentRuntime()){
                play.Enabled=true;play.Text="UPDATE VR MOD";playStatus.Text="Open Setup to install this build and its Cheats tab.";return;
            }
#endif
            if(missingHelper) playStatus.Text="Update the VR installation from Setup to add the matching DZB2 helper.";
            else playStatus.Text=ready?"Connect your PCVR headset, then launch.":"Choose your Battlefield 2 installation in Setup.";
        }

        void SetupDesktop(){
            setupPage.BackColor=FieldColors.Panel;setupPage.AutoScroll=true;
            setup.TopLevel=false;setup.FormBorderStyle=FormBorderStyle.None;setup.StartPosition=FormStartPosition.Manual;
            setup.MinimumSize=Size.Empty;setup.ClientSize=new Size(740,784);setup.BackColor=FieldColors.Panel;setup.ForeColor=FieldColors.Paper;
            foreach(Control ctrl in setup.Controls){
                if(ctrl is TextBox || ctrl is ComboBox){ctrl.BackColor=FieldColors.Well;ctrl.ForeColor=FieldColors.Paper;}
                var link=ctrl as LinkLabel;if(link!=null){link.LinkColor=FieldColors.Gold;link.ActiveLinkColor=FieldColors.Paper;link.VisitedLinkColor=FieldColors.Gold;}
                var btn=ctrl as Button;if(btn!=null){btn.FlatStyle=FlatStyle.Flat;btn.FlatAppearance.BorderColor=FieldColors.Edge;btn.BackColor=FieldColors.Well;btn.ForeColor=FieldColors.Paper;}
            }
            setup.Location=Point.Empty;setupPage.Controls.Add(setup);setup.Show();setupPage.AutoScrollMinSize=setup.Size;
        }
        Label QuestText(string text,int y,int height, Color color,float size,bool bold){
            var label=new Label{Text=text,ForeColor=color,Font=new Font("Segoe UI",size,bold?FontStyle.Bold:FontStyle.Regular),
                BackColor=Color.Transparent,AutoEllipsis=true,Anchor=AnchorStyles.Top|AnchorStyles.Left|AnchorStyles.Right};
            label.SetBounds(32,y,Math.Max(650,questPage.ClientSize.Width-64),height);questPage.Controls.Add(label);return label;
        }
        void SetupQuest(){
            questPage.BackColor=FieldColors.Panel;questPage.Size=new Size(1080,620);
            questPage.AutoScroll=true;questPage.AutoScrollMinSize=new Size(660,425);
            QuestText("Battlefield 2 on Quest",29,48,FieldColors.Gold,22,false);
#if PCVR_ONLY
            QuestText("Quest standalone is still in development. This launcher installs Battlefield 2 VR for PC.",86,60,FieldColors.Paper,11,false);
#else
            QuestText("Enable Developer Mode for your headset, connect a USB data cable, and accept the USB debugging prompt in the headset.",86,52,FieldColors.Paper,11,false);
            questFolder.AutoEllipsis=true;questFolder.ForeColor=FieldColors.Muted;
            questFolder.SetBounds(32,150,920,28);questFolder.Anchor=AnchorStyles.Top|AnchorStyles.Left|AnchorStyles.Right;
            install.SetBounds(32,193,190,45);probe.SetBounds(236,193,195,45);
            install.Click+=async delegate{await RunQuest(true);};probe.Click+=async delegate{await RunQuest(false);};
            questStatus.SetBounds(32,261,955,45);questStatus.Anchor=AnchorStyles.Top|AnchorStyles.Left|AnchorStyles.Right;questStatus.ForeColor=FieldColors.Paper;
            questStatus.Text="The first install uses your PC game files. Updates keep your saves and settings.";
#if ONEFILE
            questStatus.Text="The first map import downloads the PC conversion tools once. Your Battlefield 2 installation supplies the maps.";
#endif
            questLog.Multiline=true;questLog.ReadOnly=true;questLog.ScrollBars=ScrollBars.Vertical;
            questLog.BackColor=FieldColors.Well;questLog.ForeColor=FieldColors.Paper;questLog.BorderStyle=BorderStyle.FixedSingle;
            questLog.SetBounds(32,312,1000,240);questLog.Anchor=AnchorStyles.Top|AnchorStyles.Bottom|AnchorStyles.Left|AnchorStyles.Right;
            questLog.Visible=false;questPage.Controls.AddRange(new Control[]{questFolder,install,probe,questStatus,questLog});
#endif
        }
        void SelectPage(int index){
            if(index<0||index>=nav.Length)return;
            if(working && index==1)return;
            current=index;Panel[] pages={hero,setupPage,questPage};
            for(int i=0;i<nav.Length;i++){nav[i].BackColor=i==index?FieldColors.Gold:FieldColors.Frame;nav[i].ForeColor=i==index?FieldColors.Frame:FieldColors.Paper;pages[i].Visible=i==index;}
            pages[index].BringToFront();
            if(index==0){RefreshGames();LayoutHero();}
#if !PCVR_ONLY
            if(index==2){questFolder.Text="PC game folder   "+(String.IsNullOrWhiteSpace(setup.SelectedGameFolder)?"Choose a folder in Setup":setup.SelectedGameFolder);}
#endif
        }
#if !PCVR_ONLY
        internal static ProcessStartInfo BackendCommand(string toolFolder,string folder,bool transfer){
            string binary=Path.Combine(toolFolder,"BF2QuestTool.exe"),arguments="";
            if(!File.Exists(binary)){
                binary=Path.Combine(toolFolder,"python.exe");
                if(!File.Exists(binary)||!File.Exists(Path.Combine(toolFolder,"quest_backend.py")))throw new IOException("Quest tools are missing. Open the launcher from its complete preview folder.");
                arguments="-u quest_backend.py ";
            }
            // Canonical folder names cannot contain quotes. End a root path with a dot before quoting.
            string path=Path.GetFullPath(folder);
            if(path.EndsWith("\\",StringComparison.Ordinal))path+=".";
            arguments+=(transfer?"install":"status")+" --game \""+path+"\""+(transfer?"":" --probe");
            return new ProcessStartInfo(binary,arguments){WorkingDirectory=toolFolder,UseShellExecute=false,CreateNoWindow=true,RedirectStandardOutput=true,RedirectStandardError=true};
        }
        async Task RunQuest(bool transfer){
            if(working||setup.OperationBusy)return;
            if(String.IsNullOrWhiteSpace(setup.SelectedGameFolder)||!Directory.Exists(Path.Combine(setup.SelectedGameFolder,"mods","bf2"))){
                questStatus.Text="Choose the original Battlefield 2 installation in Setup first.";return;
            }
            working=true;install.Enabled=probe.Enabled=nav[1].Enabled=false;
            questLog.Clear();questLog.Visible=true;questStatus.Text=transfer?"Preparing the standalone installation…":"Checking the USB connection…";
            try{
                string gameFolder=setup.SelectedGameFolder;
                int result=await Task.Run(delegate{
#if ONEFILE
                    string tools=QuestBundle.Prepare(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"BF2 VR Launcher","Tools"));
#else
                    string tools=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"QuestTools");
#endif
                    var info=BackendCommand(tools,gameFolder,transfer);
                    using(var process=new Process {StartInfo=info}){
                        DataReceivedEventHandler append=delegate(object s,DataReceivedEventArgs e){
                            if(!String.IsNullOrWhiteSpace(e.Data)) BeginInvoke(new Action(delegate{questLog.AppendText(e.Data+Environment.NewLine);}));
                        };
                        process.OutputDataReceived+=append;process.ErrorDataReceived+=append;
                        process.Start();process.BeginOutputReadLine();process.BeginErrorReadLine();process.WaitForExit();return process.ExitCode;
                    }
                });
                questStatus.Text=result!=0?"The operation stopped. See the details below.":transfer?"Battlefield 2 VR installed. See the log below for launch status.":"USB check complete.";
            }catch(Exception e){questStatus.Text=e.Message;}
            finally{working=false;install.Enabled=probe.Enabled=nav[1].Enabled=true;}
        }
#endif
    }
}
