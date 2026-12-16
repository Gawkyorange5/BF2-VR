using System;
using System.ComponentModel;
using System.IO;
using System.Runtime.InteropServices;

namespace BF2VR {
    internal static class WindowsCompression {
        [DllImport("cabinet.dll", SetLastError=true)]
        static extern bool CreateDecompressor(uint algorithm, IntPtr allocation, out IntPtr handle);
        [DllImport("cabinet.dll", SetLastError=true)]
        static extern bool Decompress(IntPtr handle, byte[] input, UIntPtr inputLength,
                                      byte[] output, UIntPtr capacity, out UIntPtr written);
        [DllImport("cabinet.dll")]
        static extern bool CloseDecompressor(IntPtr handle);

        internal static MemoryStream Open(Stream packed) {
            using (packed)
            using (var reader = new BinaryReader(packed)) {
                int size = reader.ReadInt32();
                if (size <= 0 || size > 128 * 1024 * 1024)
                    throw new InvalidDataException("Unexpected bundled resource size.");
                byte[] input = reader.ReadBytes(checked((int)(packed.Length - packed.Position)));
                byte[] output = new byte[size];
                IntPtr handle;
                if (!CreateDecompressor(5, IntPtr.Zero, out handle))
                    throw new Win32Exception(Marshal.GetLastWin32Error());
                try {
                    UIntPtr written;
                    if (!Decompress(handle, input, (UIntPtr)input.Length, output, (UIntPtr)size, out written))
                        throw new Win32Exception(Marshal.GetLastWin32Error());
                    if (written.ToUInt64() != (ulong)size)
                        throw new InvalidDataException("Incomplete bundled resource.");
                    return new MemoryStream(output, false);
                } finally {
                    CloseDecompressor(handle);
                }
            }
        }
    }
}

