"""Exercise header invariants without spawning a new reader per mutation."""
from pathlib import Path
import runpy
import struct

reader = runpy.run_path(str(Path(__file__).with_name("reader.py")))
parse = reader["read_package"]
src = Path("paint.usdz").read_bytes()
root, images, rows = parse(src)
assert root == Path("paint.usdc").read_bytes()
assert images == {"maps/tile.png", "maps/idle.png"} and len(rows) == 3

def reject(data, status=18):
    try:
        parse(data)
    except SystemExit as e:
        assert e.code == status
        return
    raise AssertionError("invalid package accepted")

def patch(*changes):
    data = bytearray(src)
    for fmt, pos, value in changes:
        struct.pack_into("<"+fmt, data, pos, value)
    return bytes(data)

cd = struct.unpack_from("<I",src,len(src)-6)[0]
for name in [b"../x/idle.png", b"/tmp/idle.png", b"C:/x/idle.png", b"maps\\idle.png",
             b"maps/tile.png", b"MAPS/TILE.PNG", b"maps/idle.usd", b"maps/idle.exe"]:
    assert len(name)==len(b"maps/idle.png")
    reject(src.replace(b"maps/idle.png", name))
for n in [0,21,22,30,64,len(src)-1]:
    reject(src[:n])
reject(src+b"x")
reject(src.replace(b"paint.usdc",b"other.usdc",1))
reject(patch(("I",cd+38,0o120777<<16)))  # symbolic link
reject(patch(("I",cd+42,1)))             # local offset
reject(patch(("H",6,1),("H",cd+8,1)))   # encrypted
reject(patch(("H",8,8),("H",cd+10,8)))  # deflate
reject(patch(("I",18,0xffffffff)))       # forged size
reject(patch(("I",14,0),("I",cd+16,0))) # bad CRC
reject(patch(("H",40,1),("H",cd+56,1))) # ZIP64 extra
reject(patch(("H",len(src)-14,129),("H",len(src)-12,129)),10)
# Valid stored ZIP, without USDZ's mandatory 64-byte data alignment.
import zipfile, io
out=io.BytesIO()
with zipfile.ZipFile(out,"w") as z:
    z.writestr("root.usdc",root)
reject(out.getvalue())
print("USDZ directory checks passed")
