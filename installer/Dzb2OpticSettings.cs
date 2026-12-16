using System;
using System.Collections.Generic;
using System.IO;
using System.Text;
using System.Text.RegularExpressions;

namespace BF2VR {
    internal static class Dzb2OpticSettings {
        static string[] Sections(string file, out Encoding encoding) {
            using(var reader=new StreamReader(file,Encoding.GetEncoding(28591),true)) {
                string text=reader.ReadToEnd();
                encoding=reader.CurrentEncoding;
                return Regex.Split(text,@"(?m)(?=^[ \t]*\[)");
            }
        }

        static string LocalSection(string section) {
            var match=Regex.Match(section,@"^[ \t]*\[(weapon_optics_dzb2(?:_fit)?|vehicle_camera_dzb2)\][ \t]*(?:[;#]|\r?\n|$)",
                                  RegexOptions.IgnoreCase|RegexOptions.CultureInvariant);
            return match.Success?match.Groups[1].Value:"";
        }

        // The helper refreshes general VR settings from the base installation.
        // Local mod choices belong to the DZB2 session which last saved them.
        internal static void Refresh(string root, string local, string temporary) {
            var owned=new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
            Encoding localEncoding;
            foreach(string section in Sections(local,out localEncoding)) {
                string name=LocalSection(section);
                if(name.Length>0)owned[name]=section;
            }
            if(owned.Count==0){File.Copy(root,temporary,true);return;}
            Encoding rootEncoding;
            var result=new StringBuilder();
            foreach(string section in Sections(root,out rootEncoding))
                if(!owned.ContainsKey(LocalSection(section)))result.Append(section);
            foreach(string section in owned.Values) {
                if(result.Length>0&&result[result.Length-1]!='\n')result.AppendLine();
                result.Append(section);
            }
            File.WriteAllText(temporary,result.ToString(),rootEncoding);
        }
    }
}
