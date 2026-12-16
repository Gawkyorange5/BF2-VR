using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

// Build restore values from the player's own levels. Only literal, known
// renderer parameters are indexed. Never execute arbitrary map script text.
internal static class MapAtmospheres {
    internal static readonly string[] Fields = {
        "Skydome.skyTexture","Skydome.hasCloudLayer","Skydome.hasCloudLayer2","Skydome.flareDirection",
        "Lightmanager.skycolor","Lightmanager.ambientcolor","Lightmanager.sunColor",
        "Lightmanager.staticSunColor","Lightmanager.staticSkyColor","Lightmanager.effectSunColor",
        "Lightmanager.treeSunColor","Lightmanager.treeSkyColor","terrain.sunColor","terrain.GIColor",
        "Renderer.fogColor","Renderer.fogStartEndAndBase"
    };
    static readonly Regex Leaf = new Regex(@"^[A-Za-z0-9_. -]+$");
    static bool ValueOK(int i,string s) {
        if(i==0)return Regex.IsMatch(s,@"^[a-zA-Z0-9_./\\-]{1,180}$")&&!s.Contains("..");
        if(i==1||i==2)return s=="0"||s=="1";
        string[] parts=s.Split('/');
        return parts.Length==(i==15?4:3)&&parts.All(p=>{
            float n;return float.TryParse(p,NumberStyles.Float,CultureInfo.InvariantCulture,out n)&&!float.IsNaN(n)&&Math.Abs(n)<=100000;
        });
    }
    static string[] ReadMap(string path) {
        if(!File.Exists(path))return null;
        using(var zip=ZipFile.OpenRead(path)){
            var entry=zip.Entries.FirstOrDefault(e=>e.FullName.Equals("sky.con",StringComparison.OrdinalIgnoreCase));
            if(entry==null||entry.Length>256*1024)return null;
            using(var reader=new StreamReader(entry.Open())){
                string line;var fields=new string[Fields.Length];
                var active=new Stack<int>(); // 0 known false, 1 known true, 2 unknown
                while((line=reader.ReadLine())!=null){
                    line=line.Trim();
                    if(line.StartsWith("if ",StringComparison.OrdinalIgnoreCase)){
                        active.Push(Regex.IsMatch(line,@"^if\s+v_arg1\s*==\s*BF2Editor$",RegexOptions.IgnoreCase)?0:2);continue;
                    }
                    if(line.Equals("else",StringComparison.OrdinalIgnoreCase)&&active.Count>0){
                        int v=active.Pop();active.Push(v==2?2:1-v);continue;
                    }
                    if(line.Equals("endif",StringComparison.OrdinalIgnoreCase)&&active.Count>0){active.Pop();continue;}
                    if(active.Contains(0))continue;
                    var words=line.Split(new[]{' ','\t'},StringSplitOptions.RemoveEmptyEntries);
                    if(words.Length<2)continue;
                    int i=Array.FindIndex(Fields,k=>k.Equals(words[0],StringComparison.OrdinalIgnoreCase));
                    if(i>=0)fields[i]=!active.Contains(2)&&words.Length==2&&ValueOK(i,words[1])?words[1]:null;
                }
                return fields;
            }
        }
    }
    internal static readonly string[] SpecialForces={"night_flight","devils_perch","ghost_town","iron_gator","leviathan","mass_destruction","surge","warlord"};
    internal static string SkyFile(string level){return Path.Combine(@"mods\bf2\Common\Textures\Sky","bf2vr_sf_"+level.ToLowerInvariant()+".dds");}
    static string OptionalStamp(string mod,string map,string sky,string levelArchive,IDictionary<string,byte[]> files) {
        string context=Path.GetFileName(mod).ToLowerInvariant();
        if((context=="xpack"&&!SpecialForces.Contains(map,StringComparer.OrdinalIgnoreCase)) ||
           (context!="xpack" && !(context=="dzb2" && new[]{"Karkand_Stormfront","Daqing_Dawn","AIX_Hammer_Down"}.Contains(map,StringComparer.OrdinalIgnoreCase))) ||
           string.IsNullOrEmpty(sky)||!File.Exists(Path.Combine(mod,"Mod.desc")))return "";
        string path=sky.Replace((char)92,'/').TrimStart('/');if(!path.StartsWith("common/",StringComparison.OrdinalIgnoreCase))return "";
        string tex=path.Substring(7);if(!tex.EndsWith(".dds",StringComparison.OrdinalIgnoreCase))tex+=".dds";
        string archive=Path.Combine(mod,"Common_client.zip"), mounts=Path.Combine(mod,"ClientArchives.con");
        if(!File.Exists(archive)||!File.Exists(mounts)||!File.ReadLines(mounts).Any(l=>
            Regex.IsMatch(l,@"^\s*fileManager\.mountArchive\s+Common_client\.zip\s+Common\s*$",RegexOptions.IgnoreCase)))return "";
        using(var zip=ZipFile.OpenRead(archive)){
            var entry=zip.Entries.FirstOrDefault(e=>e.Length>128&&e.Length<=16*1024*1024&&e.FullName.Replace((char)92,'/').Equals(tex,StringComparison.OrdinalIgnoreCase));
            if(entry==null)return "";
            if(context=="xpack"&&files!=null){
                using(var stream=entry.Open())using(var copy=new MemoryStream()){
                    stream.CopyTo(copy);byte[] data=copy.ToArray();
                    if(data.Length!=entry.Length||data[0]!='D'||data[1]!='D'||data[2]!='S'||data[3]!=' ')return "";
                    files[SkyFile(map)]=data;
                }
            }
        }
        var common=new FileInfo(archive);var level=new FileInfo(levelArchive);
        return "|"+common.Length+"|"+common.LastWriteTimeUtc.ToFileTimeUtc()+"|"+level.Length+"|"+level.LastWriteTimeUtc.ToFileTimeUtc();
    }
    internal static byte[] Build(string game,IDictionary<string,byte[]> files=null) {
        var output=new StringBuilder();string mods=Path.Combine(game,"mods");
        if(Directory.Exists(mods))foreach(string mod in Directory.GetDirectories(mods)){
            string levels=Path.Combine(mod,"Levels"), m=Path.GetFileName(mod);
            if(!Leaf.IsMatch(m)||!Directory.Exists(levels))continue;
            foreach(string level in Directory.GetDirectories(levels)){
                string name=Path.GetFileName(level);if(!Leaf.IsMatch(name))continue;
                try{
                    var fields=ReadMap(Path.Combine(level,"server.zip"))??ReadMap(Path.Combine(level,"client.zip"));
                    if(fields!=null){
                        string stamp=OptionalStamp(mod,name,fields[0],Path.Combine(level,"server.zip"),files);
                        output.AppendLine(m+"|"+name+"|"+string.Join("|",fields)+stamp);
                    }
                }catch(InvalidDataException){}catch(IOException){}catch(UnauthorizedAccessException){}
            }
        }
        return new UTF8Encoding(false).GetBytes(output.ToString());
    }
}
