"""Generate small gradients, encode and validate with official KTX-Software 4.4.2."""
from pathlib import Path
from struct import pack
from subprocess import check_call
import sys, zlib

def chunk(key, data):
    return pack('>I', len(data)) + key + data + pack('>I', zlib.crc32(key+data))

for i in range(6):
    for prefix, channels in [('a', 4), ('b', 3)]:
        rows = b''.join(b'\0'+b''.join(bytes([x*32, y*32, i*40, (x+y)*17][:channels])
                         for x in range(8)) for y in range(8))
        Path(f'{prefix}{i}.png').write_bytes(b'\x89PNG\r\n\x1a\n' +
            chunk(b'IHDR', pack('>IIBBBBB',8,8,8,6 if channels==4 else 2,0,0,0)) +
            chunk(b'IDAT', zlib.compress(rows)) + chunk(b'IEND', b''))

def make(name, args, inputs='a0.png'):
    out = name+'.ktx2'
    check_call([sys.argv[1], 'create','--format', *args.split(), *inputs.split(), out])
    check_call([sys.argv[1], 'validate', out])
    check_call([sys.argv[1], 'transcode','--target','rgba8',out,name+'.ref'])

make('etc','R8G8B8A8_SRGB --encode basis-lz --generate-mipmap')
make('ea','R8G8B8_UNORM --assign-tf linear --encode basis-lz --layers 2 --generate-mipmap','b0.png b1.png')
make('uc','R8G8B8_SRGB --encode uastc --cubemap',' '.join(f'b{i}.png' for i in range(6)))
make('uz','R8G8B8A8_SRGB --encode uastc --zstd 3 --generate-mipmap')
make('orient','R8G8B8A8_SRGB --assign-texcoord-origin bottom-left --encode uastc --generate-mipmap')
