"""CC0 material fixture. Python 3 + Pillow, run after make_sample.py."""
from pathlib import Path
from PIL import Image
import base64
root=Path(__file__).parent
out=root/'材质测试'
out.mkdir(exist_ok=True)
def paint(file,fn,mode='RGB'):
    im=Image.new(mode,(128,128))
    im.putdata([fn(x,y) for y in range(128) for x in range(128)])
    im.save(out/file)
paint('wall.jpg',lambda x,y:(216,189,141) if (x+y)//12%2 else (140,83,58))
paint('normal.tga',lambda x,y:(72+(x%32)*3,120+(y%16)*4,241))
paint('roof.bmp',lambda x,y:(31,100,109) if x%24>2 and y%16>2 else (162,206,210))
paint('参数.png',lambda x,y:(2*x,2*y,255 if (x//16+y//16)%2 else 0,255 if x<y else 32),'RGBA')
paint('glow.png',lambda x,y:(255,161,60) if (x-64)**2+(y-64)**2<1000 else (10,20,32))
s=(root/'tiles.fbx').read_text().split(' Texture: 5,')[0]
# Seven disjoint UV polygons, in the same order as the source faces.
coords=[]
for i in range(7):
    if i<2:
        x=.035+.49*i
        polygon=[(x,.52),(x+.42,.52),(x+.42,.8),(x+.21,.98),(x,.8)]
        if i==1: polygon.reverse()
    else:
        x=.03+.32*((i-2)%3)
        y=.03+.24*((i-2)//3)
        polygon=[(x,y),(x+.28,y),(x+.28,y+.19),(x,y+.19)]
    coords.extend(value for point in polygon for value in point)
s=s.replace('UV: *10','UV: *60').replace('0,0,1,0,1,1,0,1,0.5,1',','.join(f'{v:.3f}' for v in coords))
s=s.replace('0,1,2,4,3,3,4,2,1,0,0,1,2,3,0,1,2,3,0,1,2,3,0,1,2,3,0,1,2,3',','.join(map(str,range(30))))
s=s.replace('  Layer: 0 {','''  LayerElementMaterial: 0 {
   Version: 101
   Name: ""
   MappingInformationType: "ByPolygon"
   ReferenceInformationType: "IndexToDirect"
   Materials: *7 {
    a: 0,0,0,0,1,1,0
   }
  }
  Layer: 0 {
   LayerElement: {
    Type: "LayerElementMaterial"
    TypedIndex: 0
   }''')
s+=''' Material: 8, "Material::Roof", "" {
  ShadingModel: "phong"
 }
'''
links=[' C: "OO",1,2',' C: "OO",2,0',' C: "OO",3,2',' C: "OO",8,2']
for i,(path,mat,props) in enumerate([
 ('wall.jpg',3,['DiffuseColor']),('roof.bmp',8,['DiffuseColor']),('normal.tga',3,['NormalMap']),
 ('参数.png',8,['Roughness','Metalness','AmbientOcclusion']),('glow.png',3,['EmissiveColor']),
 ('absent.png',8,['SpecularColor']),('mystery.png',3,[])],10):
    s+=f''' Texture: {i}, "Texture::Map{i}", "" {{
  Type: "TextureVideoClip"
  FileName: "{path}"
  RelativeFilename: "{path}"
 }}
'''
    links.extend(f' C: "OP",{i},{mat},"{prop}"' for prop in props)
packed=base64.b64encode((root/'tiles.png').read_bytes()).decode()
s+=f''' Video: 19, "Video::Loose", "Clip" {{
  Type: "Clip"
  FileName: "loose.png"
  RelativeFilename: "loose.png"
  Content: , "{packed}"
 }}
}}
Connections: {{
'''+'\n'.join(links)+'\n}\n'
(out/'小屋.fbx').write_text(s,encoding='utf8')
# A deliberately tiny articulated proxy, not a character or production rig.
bones=''
connections=[]
identity=','.join('1' if i%5==0 else '0' for i in range(16))
for i,(name,parent,indices) in enumerate([('Root',0,'0,1,5,6'),('Tip',30,'2,3,4,7,8,9')]):
    n=30+i
    count=len(indices.split(','))
    bones+=f''' Model: {n}, "Model::{name}", "LimbNode" {{
  Version: 232
  Properties70: {{
   P: "Lcl Translation", "Lcl Translation", "", "A",0,{100*i},0
   P: "Lcl Rotation", "Lcl Rotation", "", "A",0,0,0
  }}
 }}
 NodeAttribute: {n+2}, "NodeAttribute::{name}", "LimbNode" {{
  TypeFlags: "Skeleton"
 }}
 Deformer: {n+4}, "SubDeformer::{name}", "Cluster" {{
  Version: 100
  Indexes: *{count} {{
   a: {indices}
  }}
  Weights: *{count} {{
   a: {','.join(['1']*count)}
  }}
  Transform: *16 {{
   a: {identity}
  }}
  TransformLink: *16 {{
   a: {identity}
  }}
 }}
'''
    connections.extend(f' C: "OO",{a},{b}' for a,b in [(n,parent),(n+2,n),(n+4,36),(n,n+4)])
bones+=''' Deformer: 36, "Deformer::Skin", "Skin" {
  Version: 101
 }
 AnimationStack: 40, "AnimStack::Tilt", "" {
  Properties70: {
   P: "LocalStart", "KTime", "Time", "",0
   P: "LocalStop", "KTime", "Time", "",46186158000
  }
 }
 AnimationLayer: 41, "AnimLayer::Base", "" {
 }
 AnimationCurveNode: 42, "AnimCurveNode::R", "" {
  Properties70: {
   P: "d|Z", "Number", "", "A",0
  }
 }
 AnimationCurve: 43, "AnimCurve::Roll", "" {
  KeyTime: *2 {
   a: 0,46186158000
  }
  KeyValueFloat: *2 {
   a: 0,15
  }
  KeyAttrFlags: *1 {
   a: 4
  }
  KeyAttrDataFloat: *4 {
   a: 0,0,0,0
  }
  KeyAttrRefCount: *1 {
   a: 2
  }
 }
'''
connections+=[' C: "OO",36,1',' C: "OO",41,40',' C: "OO",42,41',
              ' C: "OP",42,31,"Lcl Rotation"',' C: "OP",43,42,"d|Z"']
rig=(root/'tiles.fbx').read_text().replace('\n}\nConnections: {','\n'+bones+'}\nConnections: {\n'+'\n'.join(connections))
(root/'rig.fbx').write_text(rig)
