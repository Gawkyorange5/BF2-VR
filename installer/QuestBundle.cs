using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using System.Security.Cryptography;
using System.Threading;

namespace BF2VR {
    internal static class QuestBundle {
        internal static Stream OpenPcvrResource(string name) {
            var assembly = typeof(QuestBundle).Assembly;
            var compressed = assembly.GetManifestResourceStream(name + ".lzms");
            if (compressed != null) return WindowsCompression.Open(compressed);
            var stream = assembly.GetManifestResourceStream(name + ".gz");
            return stream == null ? assembly.GetManifestResourceStream(name)
                                  : new GZipStream(stream, CompressionMode.Decompress);
        }

#if !PCVR_ONLY
        static string Hash(Stream stream) {
            using (var sha = SHA256.Create())
                return BitConverter.ToString(sha.ComputeHash(stream)).Replace("-", "").ToLowerInvariant();
        }

        static bool Matches(string path, long length, string sha) {
            if (!File.Exists(path) || new FileInfo(path).Length != length) return false;
            using (var stream = File.OpenRead(path)) return Hash(stream) == sha;
        }

        internal static string Prepare(string parent) {
            var assembly = typeof(QuestBundle).Assembly;
            const string prefix = "quest.bundle.";
            string resource = assembly.GetManifestResourceNames().Single(n => n.StartsWith(prefix, StringComparison.Ordinal));
            string id = resource.Substring(prefix.Length);
            string folder = Path.GetFullPath(Path.Combine(parent, id));
            using (var gate = new Mutex(false, @"Local\BF2VR-QuestTools-" + id)) {
                try { gate.WaitOne(); } catch (AbandonedMutexException) { }
                try {
                    Directory.CreateDirectory(folder);
                    using (var input = assembly.GetManifestResourceStream(resource))
                    using (var zip = new ZipArchive(input, ZipArchiveMode.Read)) {
                        var checks = new Dictionary<string,string>(StringComparer.Ordinal);
                        using (var reader = new StreamReader(zip.GetEntry("files.sha256").Open())) {
                            string line;
                            while ((line = reader.ReadLine()) != null) checks.Add(line.Substring(66), line.Substring(0,64));
                        }
                        foreach (var file in checks) {
                            var entry = zip.GetEntry(file.Key);
                            string path = Path.GetFullPath(Path.Combine(folder, file.Key));
                            if (!path.StartsWith(folder + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase))
                                throw new IOException("Invalid installer resource path.");
                            if (Matches(path, entry.Length, file.Value)) continue;
                            Directory.CreateDirectory(Path.GetDirectoryName(path));
                            string pending = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
                            try {
                                using (var source = entry.Open())
                                using (var target = File.Create(pending)) source.CopyTo(target);
                                if (!Matches(pending, entry.Length, file.Value)) throw new IOException("Damaged launcher resource: " + file.Key);
                                if (File.Exists(path)) File.Replace(pending, path, null);
                                else File.Move(pending, path);
                            } finally { if (File.Exists(pending)) File.Delete(pending); }
                        }
                    }
                } finally { gate.ReleaseMutex(); }
            }
            return folder;
        }
#endif
    }
}
