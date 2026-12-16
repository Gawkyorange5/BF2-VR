using System;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Collections.Generic;
using System.Security.Cryptography;
using System.Text;
using System.Web.Script.Serialization;

namespace BF2VR {
 public static class WeaponOptics {
  public sealed class Section {
   public int vs,idx,nv,nt,bone;
   public int[] cut,body;
   public string textureArchive,texture;
   public double[] matrix;
  }
  public sealed class Recipe {
   public string name,mod,archive,mesh,sha;
   public int id,vb,ib,stride,pos,norm,uv,group;
   public bool donor,receiver;
   public double[] mount;
   public double[][] rest;
   public Section[] sections;
  }
  sealed class Source : IDisposable {
   public readonly string PathName;
   public readonly ZipArchive Zip;
   readonly Dictionary<string,ZipArchiveEntry> entries=new Dictionary<string,ZipArchiveEntry>(StringComparer.OrdinalIgnoreCase);
   public Source(string folder,string path){
    PathName=path;
    string full=Path.Combine(folder,path);
    if(!File.Exists(full))return;
    Zip=ZipFile.OpenRead(full);
    foreach(var entry in Zip.Entries)entries[entry.FullName.Replace('\\','/')]=entry;
   }
   public byte[] Read(string key){
    ZipArchiveEntry e;
    if(!entries.TryGetValue(key.Replace('\\','/'),out e)||e.Length<=0||e.Length>32*1024*1024)return null;
    using(var s=e.Open())using(var b=new MemoryStream((int)e.Length)){s.CopyTo(b);return b.ToArray();}
   }
   public void Dispose(){if(Zip!=null)Zip.Dispose();}
  }
  static string Archive(Recipe r,string rel){return rel.StartsWith("mods/",StringComparison.OrdinalIgnoreCase)?rel:"mods/"+r.mod+"/"+rel;}
  static void Text(BinaryWriter w,string s){var bytes=Encoding.UTF8.GetBytes(s);w.Write(bytes.Length);w.Write(bytes);}
  static bool[] Mask(int[] spans,int n){
   var flags=new bool[n];for(int i=0;i<spans.Length;i+=2)for(int j=0;j<spans[i+1];j++)flags[spans[i]+j]=true;
   return flags;
  }
  static void SectionData(BinaryWriter w,Recipe r,Section s,byte[] mesh,int tex){
   w.Write(s.nv);w.Write(s.nt);w.Write(tex);
   var cut=Mask(s.cut,s.nt);var body=Mask(s.body,s.nt);
   // Untouched material sections use the original game's packet and index buffer.
   int kept=s.cut.Length==0?-1:3*cut.Count(x=>!x);
   w.Write(kept);
   if(kept>0)for(int i=0;i<3*s.nt;i++)if(!cut[i/3])w.Write(BitConverter.ToUInt16(mesh,r.ib+2*(s.idx+i)));
   w.Write(3*body.Count(x=>x));
   for(int i=0;i<3*s.nt;i++)if(body[i/3]){
    int index=BitConverter.ToUInt16(mesh,r.ib+2*(s.idx+i));if(index>=s.nv)throw new InvalidDataException(r.name);
    int v=r.vb+(s.vs+index)*r.stride;
    float x=BitConverter.ToSingle(mesh,v+r.pos),y=BitConverter.ToSingle(mesh,v+r.pos+4),z=BitConverter.ToSingle(mesh,v+r.pos+8);
    if(s.matrix!=null && mesh[v+r.group]==s.bone){
     var m=s.matrix;
     w.Write((float)(x*m[0]+y*m[4]+z*m[8]+m[12]));
     w.Write((float)(x*m[1]+y*m[5]+z*m[9]+m[13]));
     w.Write((float)(x*m[2]+y*m[6]+z*m[10]+m[14]));
    }else{w.Write(x);w.Write(y);w.Write(z);}
    var ny=BitConverter.ToSingle(mesh,v+r.norm+4);int shade=(int)(198+48*Math.Max(-1,Math.Min(1,ny)));
    w.Write(0xff000000U|(uint)(shade*0x010101));w.Write(mesh,v+r.uv,8);
   }
  }
  static byte[] Build(string folder,Recipe[] rules,Action<string> log){
   var paths=rules.SelectMany(r=>new[]{Archive(r,r.archive)}.Concat(r.sections.Where(s=>s.texture!=null).Select(s=>Archive(r,s.textureArchive)))).Distinct(StringComparer.OrdinalIgnoreCase).ToList();
   var sources=new List<Source>();
   try{
    foreach(var p in paths)sources.Add(new Source(folder,p));
    using(var output=new MemoryStream())using(var w=new BinaryWriter(output)){
     w.Write(Encoding.ASCII.GetBytes("OPT3"));w.Write(paths.Count);
     foreach(var path in paths){
      Text(w,path);var f=new FileInfo(Path.Combine(folder,path));
      w.Write(f.Exists?f.Length:0L);w.Write(f.Exists?f.LastWriteTimeUtc.ToFileTimeUtc():0L);
     }
     var textures=new List<byte[]>();var textureSources=new List<int>();
     var keys=new Dictionary<string,int>(StringComparer.OrdinalIgnoreCase);
     int count=0;long pos=output.Position;w.Write(count);
     foreach(var r in rules){
      if(!File.Exists(Path.Combine(folder,"mods",r.mod,"Mod.desc")))continue;
      int src=paths.FindIndex(p=>String.Equals(p,Archive(r,r.archive),StringComparison.OrdinalIgnoreCase));
      var mesh=sources[src].Read(r.mesh);if(mesh==null)continue;
      using(var sha=SHA256.Create())if(!String.Equals(BitConverter.ToString(sha.ComputeHash(mesh)).Replace("-",""),r.sha,StringComparison.OrdinalIgnoreCase))continue;
      var textureIds=new int[r.sections.Length];bool complete=true;
      for(int i=0;i<r.sections.Length;i++){
       var s=r.sections[i];int id=-1;
       if(s.texture!=null){
        var archive=Archive(r,s.textureArchive);var key=archive+"|"+s.texture;
        if(!keys.TryGetValue(key,out id)){
         int ix=paths.FindIndex(p=>String.Equals(p,archive,StringComparison.OrdinalIgnoreCase));
         var bytes=sources[ix].Read(s.texture);
         if(bytes==null||bytes.Length<128||Encoding.ASCII.GetString(bytes,0,4)!="DDS "){complete=false;break;}
         id=textures.Count;textures.Add(bytes);textureSources.Add(ix);keys.Add(key,id);
        }
       }
       textureIds[i]=id;
      }
      if(!complete)continue;
      w.Write(r.id);w.Write(src);w.Write(r.mod=="xpack"?1:0);w.Write(r.donor);w.Write(r.receiver);
      foreach(var x in r.mount)w.Write((float)x);
      w.Write(r.rest.Length);foreach(var mat in r.rest)foreach(double x in mat)w.Write((float)x);
      w.Write(r.sections.Length);
      for(int i=0;i<r.sections.Length;i++)SectionData(w,r,r.sections[i],mesh,textureIds[i]);
      count++;
     }
     w.Write(textures.Count);
     for(int i=0;i<textures.Count;i++){w.Write(textureSources[i]);w.Write(textures[i].Length);w.Write(textures[i]);}
     w.Seek((int)pos,SeekOrigin.Begin);w.Write(count);
     if(log!=null)log("Prepared "+count+" installed weapon models for "+(rules[0].mod=="dzb2"?"DZB2":"Battlefield 2 / Special Forces")+".");
     return output.ToArray();
    }
   }finally{foreach(var s in sources)s.Dispose();}
  }
  public static void AddFiles(string folder,string json,IDictionary<string,byte[]> files,Action<string> log){
   var rules=new JavaScriptSerializer { MaxJsonLength=16*1024*1024 }.Deserialize<Recipe[]>(json);
   files.Add("bf2-vr-weapon-optics.bin",Build(folder,rules.Where(r=>r.mod!="dzb2").ToArray(),log));
   if(File.Exists(Path.Combine(folder,"mods","dzb2","Mod.desc")))
    files.Add("bf2-vr-dzb2-optics.bin",Build(folder,rules.Where(r=>r.mod=="dzb2").ToArray(),log));
  }
 }
}

