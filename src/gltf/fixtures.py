"""Generate original glTF 2.0 checks in an empty temporary directory."""
import base64,copy,json,struct,sys,zlib
from pathlib import Path
root=Path(sys.argv[1])
assert root.is_dir() and not list(root.iterdir())
def data(mime,blob):
    return 'data:'+mime+';base64,'+base64.b64encode(blob).decode()
def chunk(kind,payload):
    return struct.pack('>I',len(payload))+kind+payload+struct.pack('>I',zlib.crc32(kind+payload))
img=(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>2I5B',2,1,8,2,0,0,0))+
     chunk(b'IDAT',zlib.compress(bytes([0,224,32,16,48,96,192])))+chunk(b'IEND',b''))
positions=[(-1,-1,0),(1,-1,0),(1,1,0),(-1,1,0)]
buf=b''.join(struct.pack('<10f4B',*p,0,0,1,.25,.5,.75,.5,0,255,0,255) for p in positions)
index=bytes([0,1,2,0,2,3])
def accessor(t,offset,component=5126):
    return dict(bufferView=0,componentType=component,byteOffset=offset,count=4,type=t)
def tex(uv):
    return dict(index=0,texCoord=uv)
g=dict(asset=dict(version='2.0'),scene=0,scenes=[dict(nodes=[0])],nodes=[dict(mesh=0)],
       buffers=[dict(byteLength=len(buf)+6,uri=data('application/octet-stream',buf+index))],
       bufferViews=[dict(buffer=0,byteLength=len(buf),byteStride=44),dict(buffer=0,byteOffset=len(buf),byteLength=6)],
       accessors=[dict(accessor('VEC3',0),min=[-1,-1,0],max=[1,1,0]),accessor('VEC3',12),
                  accessor('VEC2',24),accessor('VEC2',32),dict(accessor('VEC4',40,5121),normalized=True),
                  dict(bufferView=1,componentType=5121,count=6,type='SCALAR')],
       images=[dict(uri=data('image/png',img))],samplers=[dict(magFilter=9728,minFilter=9728,wrapS=33071,wrapT=33648)],
       textures=[dict(source=0,sampler=0)],
       materials=[dict(name='Channels',normalTexture=tex(1),occlusionTexture=tex(0),
           pbrMetallicRoughness=dict(baseColorTexture=tex(0),metallicRoughnessTexture=tex(1)))],
       meshes=[dict(primitives=[dict(attributes=dict(POSITION=0,NORMAL=1,TEXCOORD_0=2,TEXCOORD_1=3,COLOR_0=4),indices=5,material=0)])])
def write(name,v):
    (root/(name+'.gltf')).write_text(json.dumps(v))
write('channels',g)
write('instances',dict(g,nodes=[dict(translation=[4,5,6],children=[1,2]),
    dict(mesh=0,scale=[-2,3,1]),dict(mesh=0,translation=[10,0,0],rotation=[0,0,2**-.5,2**-.5])]))
for name,uri in [('outside','%2e%2e/x.bin'),('remote','https://example.invalid/m.bin'),
                 ('absolute','/foo'),('corrupt','data:application/octet-stream;base64,B!AA')]:
    write(name,dict(g,buffers=[dict(byteLength=len(buf)+6,uri=uri)]))
write('required',dict(g,extensionsRequired=['TEST_unknown'],extensionsUsed=['TEST_unknown']))
write('cycle',dict(g,nodes=[dict(children=[0])]))
write('offset',dict(g,bufferViews=[dict(g['bufferViews'][0],byteOffset=4294967295),g['bufferViews'][1]]))
write('badindex',dict(g,buffers=[dict(byteLength=len(buf)+6,uri=data('application/octet-stream',buf+index[:-1]+b'\x04'))]))
bad=copy.deepcopy(g)
bad['materials'][0]['normalTexture']['texCoord']=2
write('missinguv',bad)
(root/'short.glb').write_bytes(b'glTF'+struct.pack('<II',2,32))
for name,offset in [('oversize',1000001),('badnumber',-1)]:
    bad=copy.deepcopy(g)
    bad['accessors'][0]['count']=offset
    write(name,bad)
bad=copy.deepcopy(g)
bad['bufferViews'][0]['byteStride']=3
write('badstride',bad)
bad=copy.deepcopy(g)
bad['accessors'][0]['sparse']=dict(count=1,indices=dict(bufferView=1,componentType=5121),values=dict(bufferView=0))
write('sparse',bad)
write('deep',dict(g,nodes=[dict(children=[i+1]) for i in range(66)]+[dict(mesh=0)]))
write('badimage',dict(g,images=[dict(uri=data('image/png',b'bad'))]))
bad=copy.deepcopy(g)
norm=2**-.5
other=b''.join(struct.pack('<10f4B',*p,norm,norm,0,.25,.5,.75,.5,0,255,0,255) for p in positions)
bad['buffers'][0]['uri']=data('application/octet-stream',other+index)
bad['nodes'][0]['scale']=[-2,3,1]
write('normals',bad)
plain=copy.deepcopy(g)
plain['meshes'][0]['primitives']=[dict(attributes=dict(POSITION=0))]
plain['accessors'][0]['count']=3
write('plain',plain)

# Skin under a translated parent. Mesh transform must not be applied twice.
rig=copy.deepcopy(g)
rig['nodes']=[dict(children=[1,2,3],translation=[1,0,0]),dict(mesh=0,skin=0,translation=[42,0,0]),
              {},dict(translation=[2,0,0])]
payload=bytearray()
def add(kind,rows,code='f'):
    i=len(rig['accessors'])
    blob=b''.join(struct.pack('<'+code*len(row),*row) for row in rows)
    rig['accessors'].append(dict(bufferView=len(rig['bufferViews']),componentType=5126 if code=='f' else 5121,
                                 type=kind,count=len(rows)))
    rig['bufferViews'].append(dict(buffer=1,byteOffset=len(payload),byteLength=len(blob)))
    payload.extend(blob)
    return i
attrs=rig['meshes'][0]['primitives'][0]['attributes']
attrs['JOINTS_0']=add('VEC4',[(0,1,0,0)]*4,'B')
attrs['WEIGHTS_0']=add('VEC4',[(.25,.75,0,0)]*4)
ibm=add('MAT4',[(1,0,0,0,0,1,0,0,0,0,1,0,x,0,0,1) for x in (0,-2)])
rig['skins']=[dict(joints=[2,3],inverseBindMatrices=ibm)]
times=add('SCALAR',[(0,),(2,)])
rig['accessors'][times].update(min=[0],max=[2])
def clip(node,path,rows,mode='LINEAR'):
    out=add('VEC4' if path=='rotation' else 'VEC3',rows)
    return dict(channels=[dict(sampler=0,target=dict(node=node,path=path))],
                samplers=[dict(input=times,output=out,interpolation=mode)])
rig['animations']=[clip(3,'translation',[(2,0,0),(4,0,0)]),
                   clip(0,'rotation',[(0,0,0,1),(0,0,1,0)]),
                   clip(0,'scale',[(1,1,1),(2,1,1)],'STEP'),
                   clip(0,'scale',[(1,1,1),(-1,1,1)])]
def saveRig(name,blob):
    rig['buffers'][1:]=[dict(byteLength=len(blob),uri=data('application/octet-stream',blob))]
    write(name,rig)
saveRig('weighted',payload)
rig['nodes'][0]['children']=[1,2]
rig['nodes'][2]['children']=[4]
rig['nodes'].append(dict(translation=[0,1,0],children=[3]))
saveRig('helper',payload)
rig['nodes'].pop()
del rig['nodes'][2]['children']
rig['nodes'][0]['children']=[1,2,3]
saveRig('badjoint',bytes([2])+payload[1:])
saveRig('badweight',payload[:16]+bytes(16)+payload[32:])
rig['animations'][0]['samplers'][0]['interpolation']='INVALID'
saveRig('badmode',payload)
rig['animations']=rig['animations'][1:2]
rig['skins'][0].pop('inverseBindMatrices')
saveRig('identitybind',payload)
# A reflected rigid mesh with animated ancestor. Normals rotate with the mesh.
rig.pop('skins')
rig['nodes']=[dict(children=[1]),dict(mesh=0,scale=[-2,1,1])]
attrs.pop('JOINTS_0')
attrs.pop('WEIGHTS_0')
rig['animations']=[clip(0,'rotation',[(0,0,0,1),(0,1,0,0)])]
saveRig('rigid',payload)
rig['animations']=[clip(0,'translation',[(0,0,0)]*6,'CUBICSPLINE')]
saveRig('cubic',payload)
