"""Hand-computed chunks. Optional Assimp test uses only our own Blender cube OBJ."""
import struct,sys,subprocess,tempfile
from pathlib import Path
def pack(fmt,*args):return struct.pack('<'+fmt,*args)
def block(tag,data):return pack('HI',tag,len(data)+6)+data
def track(x,count=1):return block(0xb020,pack('HIIIIH3f',0,0,0,count,0,0,x,0,0))
def node(name,parent,payload):
    return block(0xb002,block(0xb010,name+b'\0'+pack('HHh',0,0,parent))+payload)
def mesh(mode):
    value=float('nan') if mode=='nan' else 10
    points=block(0x4110,pack('H9f',3,value,1,2,12,1,2,10,4,2))
    group=block(0x4130,b'green\0'+pack('HH',1,0))
    faces=block(0x4120,pack('5H',1,0,1,3 if mode=='badindex' else 2,0)+group*(2 if mode=='duplicate' else 1))
    matrix=block(0x4160,pack('12f',1,0,0,0,1,0,0,0,1,10,0,0))
    obj=block(0x4000,b'tri\0'+block(0x4100,points+faces+matrix))
    color=block(0xa020,block(0x11,bytes([0,255,0])))
    if mode=='unsafe':color+=block(0xa200,block(0xa300,b'..\\data.png\0'))
    material=block(0xafff,block(0xa000,b'green\0')+color)
    keys=node(b'tri',0 if mode=='self' else -1,track(20,2 if mode=='multi' else 1))
    if mode=='rotation':keys=node(b'tri',-1,block(0xb021,b''))
    if mode=='parent':keys=node(b'base',-1,track(5))+node(b'tri',0,track(20))
    body=block(0x3d3d,obj+material)
    if mode!='editor':body+=block(0xb000,keys)
    return block(0x4d4d,body)
def cases(folder):
    for name in ['editor','local','parent','badindex','nan','unsafe','multi','self','rotation','duplicate']:
        (folder/(name+'.3ds')).write_bytes(mesh(name))
    for name,data in [('short',mesh('editor')[:-1]),('overflow',block(0x4d4d,pack('HI',0x3d3d,0xffffffff))),
                      ('hole',block(0x4d4d,b'\0')),('zero',block(0x4d4d,bytes(6)))]:
        (folder/(name+'.3ds')).write_bytes(data)
def export(folder):
    import ctypes as c
    a=c.CDLL('libassimp.so.5')
    a.aiImportFile.restype=c.c_void_p
    jobs=[('cube.obj',b'3ds','cube.3ds'),('cube.3ds',b'obj','back.obj')]
    for name in ['editor','local','parent']:jobs.append((name+'.3ds',b'obj',name+'.obj'))
    for src,fmt,dst in jobs:
        assert not (folder/dst).exists()
        scene=a.aiImportFile(bytes(folder/src),8)
        assert scene
        try:assert a.aiExportScene(c.c_void_p(scene),fmt,bytes(folder/dst),0)==0
        finally:a.aiReleaseImport(c.c_void_p(scene))
    for name,x in [('editor',10),('local',20),('parent',25)]:
        lines=(folder/(name+'.obj')).read_text().splitlines()
        positions=[tuple(map(float,line.split()[1:])) for line in lines if line.startswith('v ')]
        assert positions==[(x,2,-1),(x+2,2,-1),(x,2,-4)]
if __name__=='__main__':
    if len(sys.argv)==2:
        with tempfile.TemporaryDirectory() as tmp:
            cases(Path(tmp))
            subprocess.run([sys.argv[1],tmp],check=True)
    else:
        folder=Path(sys.argv[2]).resolve()
        cases(folder)
        export(folder)
        subprocess.run([sys.argv[1],folder,'compare'],check=True)
