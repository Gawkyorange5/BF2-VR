"""Build the public, PC-only BF2-VR launcher on Windows."""
from pathlib import Path
from windows_compression import compress
import json
import os
import subprocess
import tempfile
from build_art_compiler import build as build_art_compiler
from runtime_artwork import verify_payload

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build"
INSTALLER = ROOT / "installer"

def main():
    verify_payload(ROOT / "payload/RFX.dll")
    art = build_art_compiler()
    csc = Path(os.environ["WINDIR"]) / "Microsoft.NET/Framework/v4.0.30319/csc.exe"
    output = BUILD / "BF2-VR-Setup.exe"
    command = [str(csc), "/nologo", "/codepage:65001", "/platform:x86", "/optimize+", "/target:winexe",
               "/define:ONEFILE;PCVR_ONLY;LIVE_SCALE", "/main:BF2VR.LauncherProgram", "/out:" + str(output)]
    for assembly in ("System.Windows.Forms","System.Drawing","System.Web.Extensions","System.IO.Compression","System.IO.Compression.FileSystem"):
        command.append("/r:" + assembly + ".dll")
    resources = json.loads((INSTALLER / "launcher-resources.json").read_text())
    with tempfile.TemporaryDirectory(dir=BUILD) as tmp:
        for label, relative in resources.items():
            source = ROOT / relative
            if label != "launcher.artwork.png":
                label = label.removesuffix(".gz") + ".lzms"
                packed = Path(tmp) / label
                packed.write_bytes(compress(source.read_bytes()))
                source = packed
            command.append("/resource:" + str(source) + "," + label)
        command.append("/resource:" + str(art) + ",pcvr.art-compiler.lzms")
        names = ("BattlefieldLauncher", "InstallEngine", "WindowsCompression", "LocalArtwork", "MaintenanceGate", "MapAtmospheres",
                 "PeImage", "QuestBundle", "ReloadAudioBuilder", "ResolutionChoice", "RuntimeBuildInfo", "SetupForm", "WeaponOptics")
        subprocess.run(command + [str(INSTALLER / (name + ".cs")) for name in names], check=True)
    print(output)

if __name__ == "__main__":
    main()
