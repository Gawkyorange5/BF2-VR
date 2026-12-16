using System;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Reflection;
using System.Threading.Tasks;

namespace BF2VR {
    internal static class LocalArtwork {
        internal static void Prepare(string folder, string stagedRuntime, Action<string> log) {
            string scratch = Path.Combine(Path.GetTempPath(), "BF2VR-art-" + Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(scratch);
            try {
                using (Stream resource = WindowsCompression.Open(Assembly.GetExecutingAssembly().GetManifestResourceStream("pcvr.art-compiler.lzms")))
                using (var zip = new ZipArchive(resource, ZipArchiveMode.Read)) {
                    foreach (var entry in zip.Entries) {
                        string destination = Path.GetFullPath(Path.Combine(scratch, entry.FullName));
                        if (!destination.StartsWith(scratch + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase))
                            throw new InvalidDataException("Invalid PC artwork compiler entry.");
                        Directory.CreateDirectory(Path.GetDirectoryName(destination));
                        using (var output = new FileStream(destination, FileMode.CreateNew, FileAccess.Write))
                        using (var input = entry.Open()) input.CopyTo(output);
                    }
                }
                string result = Path.Combine(scratch, "runtime.out");
                var start = new ProcessStartInfo {
                    FileName = Path.Combine(scratch, "python.exe"),
                    Arguments = "-I -B compile_art.py " + Quote(folder) + " " + Quote(stagedRuntime) + " " + Quote(result),
                    WorkingDirectory = scratch,
                    UseShellExecute = false,
                    CreateNoWindow = true,
                    RedirectStandardError = true,
                    RedirectStandardOutput = true
                };
                log("Reading sight and muzzle-flash artwork from your installed game files...");
                using (var process = Process.Start(start)) {
                    Task<string> output = process.StandardOutput.ReadToEndAsync();
                    Task<string> error = process.StandardError.ReadToEndAsync();
                    process.WaitForExit();
                    if (process.ExitCode != 0)
                        throw new IOException("Could not prepare local artwork. " + error.Result.Trim());
                    log(output.Result.Trim());
                }
                byte[] rebuilt = File.ReadAllBytes(result);
                if (new PeImage(rebuilt).TextHash() != RuntimeBuildInfo.Code)
                    throw new InvalidDataException("Local artwork changed the runtime code.");
                // Only this unpublished staged copy is written. InstallEngine
                // journals the eventual replacement and handles rollback.
                File.WriteAllBytes(stagedRuntime, rebuilt);
            } finally {
                if (Directory.Exists(scratch)) Directory.Delete(scratch, true);
            }
        }

        static string Quote(string path) {
            // These are Windows file paths. Folder may be a drive root, whose
            // trailing backslash needs doubling before a closing quote.
            int trailing = path.Length - path.TrimEnd('\\').Length;
            return "\"" + path + new string('\\', trailing) + "\"";
        }
    }
}

