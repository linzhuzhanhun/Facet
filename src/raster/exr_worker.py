"""Trusted interpreter, no file paths from input. Sealed stdin and bounded stdout."""
import ctypes as c
import io
import os
import resource as r
import signal
import struct
import sys

if sys.argv[1]:
    sys.path.insert(0, sys.argv[1])
import numpy as np
import OpenEXR as exr

def require(condition, code=1):
    if not condition:
        os._exit(code)

def isolate():
    require(exr.__version__ == "3.5.5")
    exr.set_global_thread_count(0)
    exr.setMaxImageSize(8192, 8192)
    exr.setMaxTileSize(1, 1)
    lib = c.CDLL("libseccomp.so.2")
    lib.seccomp_init.restype = c.c_void_p
    lib.seccomp_rule_add.argtypes = [c.c_void_p, c.c_uint32, c.c_int, c.c_uint]
    lib.seccomp_load.argtypes = [c.c_void_p]
    ctx = lib.seccomp_init(0x80000000)  # kill process
    require(ctx)
    for name in ("read write close brk mmap munmap mremap mprotect madvise futex "
                 "clock_gettime rt_sigreturn exit exit_group").split():
        nr = lib.seccomp_syscall_resolve_name(name.encode())
        require(nr >= 0 and lib.seccomp_rule_add(ctx, 0x7fff0000, nr, 0) == 0)
    for key, limit in [(r.RLIMIT_AS, 640 << 20), (r.RLIMIT_CPU, 4), (r.RLIMIT_CORE, 0),
                       (r.RLIMIT_FSIZE, (64 << 20)+24), (r.RLIMIT_NOFILE, 3)]:
        r.setrlimit(key, (limit, limit))
    signal.alarm(5)
    require(lib.seccomp_load(ctx) == 0)

def decode():
    data = sys.stdin.buffer.read((72 << 20)+1)
    require(8 <= len(data) <= 72 << 20 and data[:4] == b'\x76\x2f\x31\x01')
    require(int.from_bytes(data[4:8], 'little') in (2, 2 | 0x400),43)
    file = exr.File(io.BytesIO(data), True, True, 0)
    require(len(file.parts) == 1,43)
    h = file.header()
    require(h['type'] == exr.scanlineimage,43)
    require(h['pixelAspectRatio'] == 1,40)
    require(h['compression'] in (exr.NO_COMPRESSION, exr.ZIP_COMPRESSION,
                                exr.ZIPS_COMPRESSION, exr.RLE_COMPRESSION),43)
    def bounds(key):
        return tuple(int(v) for pair in h[key] for v in pair)
    x,y,right,bottom = bounds('dataWindow')
    require(bounds('displayWindow') == (x,y,right,bottom),40)
    w,hgt = right-x+1,bottom-y+1
    require(0 < w <= 8192 and 0 < hgt <= 8192 and w*hgt <= 4194304)
    require(max(abs(x),abs(y),abs(right),abs(bottom)) <= 1048576)
    names = {ch.name for ch in h['channels']}
    require(len(names) == len(h['channels']))
    require(all(ch.xSampling == ch.ySampling == 1 for ch in h['channels']),41)
    order = next((s for s in ('RGB','RGBA','Y') if names == set(s)), None)
    require(order,42)
    full = exr.File(io.BytesIO(data), True, False, 0)
    require(len(full.parts) == 1 and set(full.channels()) == names)
    pixels = np.empty((hgt,w,len(order)), dtype='<f4')
    mask = 0
    for i,key in enumerate(order):
        a = full.channels()[key].pixels
        require(a.shape == (hgt,w) and a.dtype in (np.float16,np.float32),42)
        mask |= int(a.dtype == np.float32) << i
        pixels[:,:,i] = a
    header = struct.pack('<IIiiII',w,hgt,x,y,len(order),mask)
    require(os.write(1,header) == 24 and os.write(1,pixels) == pixels.nbytes)

if __name__ == '__main__':
    isolate()
    try:
        if sys.argv[-1] != '--check':
            decode()
        os._exit(0)
    except BaseException:
        os._exit(1)
