# Building the PCVR launcher

On Windows 10 or 11 with Python 3.10 or later and the .NET Framework 4.x compiler, run the following from the repository root.

    python tools/build_setup.py

The result is **build/BF2-VR-Setup.exe**. The build tool downloads pinned upstream Python, NumPy and Pillow packages on first use and verifies their SHA-256 hashes. It caches them in build/upstream. The released launcher works offline and contains its own 32-bit artwork compiler. Its Main, Setup and Standalone tabs use the same PCVR interface.

## Runtime inputs

The reviewed runtime in payload/RFX.dll has empty art and sound slots. Setup reads the appropriate local BF2, Special Forces and DZB2 archives, checks asset hashes, and prepares the native sights, muzzle-flash geometry, textures and audio. The player supplies the original game executable. Local installations and the generated artwork are private build inputs.

The source in src/RFX implements the native PCVR runtime. To work on a native rebuild, create a private copy of src and use the Visual Studio Win32 RunWDebugger configuration, v145 toolset and the DirectX SDK (June 2010). Run tools/prepare_audio_placeholders.py and copy the generated silent PCM inputs into the private source copy. Generate the local native art headers with the following command, then copy the five headers from build/native-artwork into the private RFX source directory.

    python tools/runtime_artwork.py "C:\Games\Battlefield 2\RFX.dll"

Use a locally installed runtime from this release. It contains the artwork for the mods installed on that PC. Recompiling the native project can change layout and code identity. The release tool verifies the accepted payload identity and artwork offsets before packaging. A new native build needs its own reviewed layout and installer compatibility checks.

## Other components

Installer and launcher source is under installer. Native dependencies and license notices are documented in THIRD_PARTY.md. The included payload binaries keep the existing desktop settings, optional Steam loader, OpenXR loader and DZB2 helper. Historical releases and their verification notes remain available on GitHub.
