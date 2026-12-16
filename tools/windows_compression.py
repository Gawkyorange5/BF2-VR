"""Solid LZMS compression (Windows 8 and later)."""
import ctypes
from ctypes import wintypes
import struct

def compress(data):
    lib=ctypes.WinDLL("cabinet.dll",use_last_error=True)
    handle=ctypes.c_void_p()
    lib.CreateCompressor.argtypes=[wintypes.DWORD,ctypes.c_void_p,ctypes.POINTER(ctypes.c_void_p)]
    lib.Compress.argtypes=[ctypes.c_void_p,ctypes.c_void_p,ctypes.c_size_t,ctypes.c_void_p,
                           ctypes.c_size_t,ctypes.POINTER(ctypes.c_size_t)]
    lib.CloseCompressor.argtypes=[ctypes.c_void_p]
    if not lib.CreateCompressor(5,None,ctypes.byref(handle)):raise ctypes.WinError(ctypes.get_last_error())
    try:
        blocksize=wintypes.DWORD(4 * 1024 * 1024)
        lib.SetCompressorInformation.argtypes=[ctypes.c_void_p,ctypes.c_int,ctypes.c_void_p,ctypes.c_size_t]
        if not lib.SetCompressorInformation(handle,1,ctypes.byref(blocksize),ctypes.sizeof(blocksize)):
            raise ctypes.WinError(ctypes.get_last_error())
        count=ctypes.c_size_t()
        lib.Compress(handle,data,len(data),None,0,ctypes.byref(count))
        if ctypes.get_last_error()!=122 or not count.value:raise ctypes.WinError(ctypes.get_last_error())
        out=ctypes.create_string_buffer(count.value)
        if not lib.Compress(handle,data,len(data),out,count.value,ctypes.byref(count)):
            raise ctypes.WinError(ctypes.get_last_error())
        return struct.pack("<I",len(data))+out.raw[:count.value]
    finally:
        lib.CloseCompressor(handle)

