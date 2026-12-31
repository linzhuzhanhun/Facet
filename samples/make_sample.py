"""Generate original test data, Python 3 standard library only."""
import base64, struct, zlib
from pathlib import Path
root=Path(__file__).parent
def chunk(tag, data):
    return struct.pack(">I",len(data))+tag+data+struct.pack(">I",zlib.crc32(tag+data))
def png():
    pixels=bytearray()
    for y in range(128):
        pixels.append(0)
        for x in range(128):
            rgb=(248,164,61) if (x//32+y//32)%2 else (35,148,169)
            if 60<=x<68 or 60<=y<68: rgb=(255,238,196)
            pixels.extend((*rgb,255 if x<64 else 175))
    return (b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack(">IIBBBBB",128,128,8,6,0,0,0))
            +chunk(b'IDAT',zlib.compress(pixels))+chunk(b'IEND',b''))
data=png()
(root/'tiles.png').write_bytes(data)
s=(root/'house.fbx').read_text().replace('missing.png','tiles.png')
s=s.replace('  PolygonVertexIndex:', '''  LayerElementUV: 0 {
   Version: 101
   Name: "UV0"
   MappingInformationType: "ByPolygonVertex"
   ReferenceInformationType: "IndexToDirect"
   UV: *10 {
    a: 0,0,1,0,1,1,0,1,0.5,1
   }
   UVIndex: *30 {
    a: 0,1,2,4,3,3,4,2,1,0,0,1,2,3,0,1,2,3,0,1,2,3,0,1,2,3,0,1,2,3
   }
  }
  LayerElementColor: 0 {
   Version: 101
   Name: "Paint"
   MappingInformationType: "ByVertice"
   ReferenceInformationType: "Direct"
   Colors: *40 {
    a: 1,0,0,1,0,1,0,1,0,0,1,0.3,1,1,0,1,1,0,1,0.5,1,0,0,1,0,1,0,1,0,0,1,0.3,1,1,0,1,1,0,1,0.5
   }
  }
  Layer: 0 {
   Version: 100
   LayerElement: {
    Type: "LayerElementUV"
    TypedIndex: 0
   }
   LayerElement: {
    Type: "LayerElementColor"
    TypedIndex: 0
   }
  }
  PolygonVertexIndex:''')
s=s.replace('  ShadingModel:', '''  Properties70: {
   P: "DiffuseColor", "Color", "", "A",1,1,1
  }
  ShadingModel:''')
s=s.replace(' Texture: 4,',''' Texture: 5, "Texture::Mystery", "" {
  Type: "TextureVideoClip"
  FileName: "missing.png"
  RelativeFilename: "missing.png"
 }
 Texture: 4,''')
(root/'tiles.fbx').write_text(s)
s=s.replace("tiles.png","packed.png").replace(' Texture: 4,',''' Video: 6, "Video::Packed", "Clip" {
  Type: "Clip"
  FileName: "packed.png"
  RelativeFilename: "packed.png"
  Content: , "'''+base64.b64encode(data).decode()+'''"
 }
 Texture: 4,''').replace(' C: "OO",1,2',' C: "OO",6,4\n C: "OO",1,2')
(root/'packed.fbx').write_text(s)
