"""Generate local fixtures in an empty test build directory."""
from pxr import Sdf, Usd, UsdGeom

s = Usd.Stage.CreateInMemory()
UsdGeom.SetStageUpAxis(s, "Z")
UsdGeom.SetStageMetersPerUnit(s, .01)
root = UsdGeom.Xform.Define(s, "/Base")
m = UsdGeom.Mesh.Define(s, "/Base/Panel")
m.CreateSubdivisionSchemeAttr("none")
m.CreatePointsAttr([(0,0,0),(2,0,0),(2,0,2),(0,0,2)])
m.CreateFaceVertexCountsAttr([4])
m.CreateFaceVertexIndicesAttr([0,1,2,3])
m.CreateNormalsAttr([(1,-1,0)] * 4)
m.SetNormalsInterpolation("faceVarying")
m.CreateDisplayColorPrimvar("vertex").Set([(1,0,0),(0,1,0),(0,0,1),(1,1,0)])
uv = UsdGeom.PrimvarsAPI(m).CreatePrimvar("st",Sdf.ValueTypeNames.TexCoord2fArray,"faceVarying")
uv.Set([(0,0),(0,1),(1,1),(1,0)])
uv.SetIndices([0,3,2,1])
for i in (1,2,3):
    xf = UsdGeom.Xform.Define(s, "/Copy"+str(i))
    xf.AddTranslateOp().Set((3*i,0,0))
    xf.AddScaleOp().Set((.5,1,1))
    xf.GetPrim().GetReferences().AddInternalReference("/Base")
    xf.GetPrim().SetInstanceable(True)
    if i == 3:
        xf.MakeInvisible()
for name in ("panel.usda","panel.usdc","panel.usd"):
    s.GetRootLayer().Export(name)
uv.SetIndices([0,1,2,99])
s.GetRootLayer().Export("bad.usdc")
layer = Sdf.Layer.CreateAnonymous()
layer.subLayerPaths = ["missing.usda"]
layer.Export("external.usda")
# No authored metrics, subdivision cage, unknown schema, mirrored winding.
plain = Usd.Stage.CreateInMemory()
q = UsdGeom.Mesh.Define(plain, "/Plain")
q.CreatePointsAttr([(0,0,0),(1,0,0),(0,1,0)])
q.CreateFaceVertexCountsAttr([3])
q.CreateFaceVertexIndicesAttr([0,1,2])
q.AddScaleOp().Set((-1,1,1))
plain.DefinePrim("/Tag","ExampleUnsupported")
plain.GetRootLayer().Export("plain.usda")
deep = Usd.Stage.CreateInMemory()
UsdGeom.Xform.Define(deep, "/" + "/".join(["Level"]*65))
deep.GetRootLayer().Export("deep.usda")

# Nonzero playback range, independent visibility keys and changing topology.
motion = Usd.Stage.CreateInMemory()
motion.SetTimeCodesPerSecond(12)
motion.SetStartTimeCode(101)
motion.SetEndTimeCode(125)
parent = UsdGeom.Xform.Define(motion, "/Motion")
move = parent.AddTranslateOp()
move.Set((0,0,0),101)
move.Set((6,0,0),125)
shape = UsdGeom.Mesh.Define(motion, "/Motion/Sheet")
shape.CreateSubdivisionSchemeAttr("none")
for t, width, count in [(101,1,3),(109,3,3),(117,3,4),(125,4,4)]:
    shape.CreatePointsAttr().Set([(0,0,0),(width,0,0),(width,1,0),(0,1,0)][:count], t)
    shape.CreateFaceVertexCountsAttr().Set([count], t)
    shape.CreateFaceVertexIndicesAttr().Set(list(range(count)), t)
    shape.CreateNormalsAttr().Set([(0,0,1)]*count,t)
    shape.SetNormalsInterpolation("vertex")
    shape.CreateDisplayColorAttr().Set([(1,0.1,0.3)]*count,t)
    shape.GetDisplayColorPrimvar().SetInterpolation("vertex")
for t, state in [(101,"inherited"),(112,"invisible"),(117,"inherited")]:
    parent.CreateVisibilityAttr().Set(state,t)
motion.GetRootLayer().Export("motion.usdc")
shape.GetFaceVertexIndicesAttr().Set([0,1,99],109)
motion.GetRootLayer().Export("broken.usda")

# Two overlapping quads, far surface authored last. No playback range metadata.
depth = Usd.Stage.CreateInMemory()
depth.SetTimeCodesPerSecond(10)
for name, z, rgb in [("Near", .25, (1,0,0)), ("Far", 0, (0,1,0))]:
    quad = UsdGeom.Mesh.Define(depth, "/"+name)
    quad.CreatePointsAttr([(-1,-1,z),(1,-1,z),(1,1,z),(-1,1,z)])
    quad.CreateFaceVertexIndicesAttr([0,1,2,3])
    quad.CreateFaceVertexCountsAttr([4])
    quad.CreateDisplayColorPrimvar("constant").Set([rgb])
    if z:
        quad.CreateVisibilityAttr().Set("inherited", -3)
        quad.CreateVisibilityAttr().Set("invisible", 7)
depth.GetRootLayer().Export("depth.usda")

fx = Usd.Stage.CreateInMemory()
fx.SetTimeCodesPerSecond(2)
group = UsdGeom.Xform.Define(fx, "/FX")
group.AddTranslateOp().Set((2,1,0))
dots = UsdGeom.Points.Define(fx, "/FX/Dots")
paths = UsdGeom.BasisCurves.Define(fx, "/FX/Lines")
paths.CreateTypeAttr("linear")
paths.CreateWrapAttr("periodic")
for t, n in enumerate([3,2,0,1]):
    dots.CreatePointsAttr().Set([(1,0,0),(1,1,0),(2,0,0)][:n], t)
    dots.CreateIdsAttr().Set([8,9,10][:n], t)
    paths.CreatePointsAttr().Set([(-1,0,0),(-1,1,0),(0,1,0)] if n else [],t)
    paths.CreateCurveVertexCountsAttr().Set([3] if n else [],t)
fx.GetRootLayer().Export("effects.usdc")
paths.GetTypeAttr().Set("cubic")
fx.GetRootLayer().Export("cubic.usda")

# USDZ examples use the official ZIP writer and a generated 1x1 PNG.
import binascii
import pathlib
import struct
import zlib
from pxr import UsdShade, UsdUtils

def chunk(tag, value):
    return struct.pack(">I",len(value))+tag+value+struct.pack(">I",binascii.crc32(tag+value))

png = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR",struct.pack(">IIBBBBB",1,1,8,2,0,0,0)) +
       chunk(b"IDAT",zlib.compress(bytes([0,200,150,60]))) + chunk(b"IEND",b""))
pathlib.Path("tile.png").write_bytes(png)

def pack(name, layer, images=False):
    writer = Sdf.ZipFileWriter.CreateNew(name)
    assert writer.AddFile(layer, layer)
    if images:
        assert writer.AddFile("tile.png","maps/tile.png")
        assert writer.AddFile("tile.png","maps/idle.png")
    assert writer.Save()
    assert Sdf.ZipFile.Open(name).GetFileNames()[0] == layer

assert UsdUtils.CreateNewUsdzPackage(Sdf.AssetPath("panel.usdc"),"panel.usdz")
pack("motion.usdz","motion.usdc")
pack("ascii.USDZ","panel.usda")
pack("external.usdz","external.usda")
pack("effects.usdz","effects.usdc")

textured=Usd.Stage.Open("panel.usdc")
material=UsdShade.Material.Define(textured,"/Paint")
surface=UsdShade.Shader.Define(textured,"/Paint/Surface")
surface.CreateIdAttr("UsdPreviewSurface")
texture=UsdShade.Shader.Define(textured,"/Paint/Texture")
texture.CreateIdAttr("UsdUVTexture")
asset=texture.CreateInput("file",Sdf.ValueTypeNames.Asset)
asset.Set(Sdf.AssetPath("maps/tile.png"))
rgb=texture.CreateOutput("rgb",Sdf.ValueTypeNames.Float3)
surface.CreateInput("diffuseColor",Sdf.ValueTypeNames.Color3f).ConnectToSource(rgb)
material.CreateSurfaceOutput().ConnectToSource(surface.CreateOutput("surface",Sdf.ValueTypeNames.Token))
UsdShade.MaterialBindingAPI.Apply(textured.GetPrimAtPath("/Base/Panel")).Bind(material)
for name, path in (("paint","maps/tile.png"),("missing","maps/lost.png"),("escape","../tile.png"),
                   ("url","https://example.invalid/tile.png")):
    asset.Set(Sdf.AssetPath(path))
    textured.GetRootLayer().Export(name+".usdc")
    pack(name+".usdz",name+".usdc",True)
verified = Usd.Stage.Open("paint.usdz")
assert verified.GetPrimAtPath("/Base/Panel").IsValid()
assert verified.GetPrimAtPath("/Paint/Texture").GetAttribute("inputs:file").Get().resolvedPath
# Keep the valid package untouched for positive and negative comparisons.
original = pathlib.Path("paint.usdz").read_bytes()
pathlib.Path("truncated.usdz").write_bytes(original[:-9])
pathlib.Path("traversal.usdz").write_bytes(original.replace(b"maps/idle.png", b"../x/idle.png"))
pathlib.Path("duplicate.usdz").write_bytes(original.replace(b"maps/idle.png", b"maps/tile.png"))

# Even unused assets, inactive specs and metadata must not introduce dependencies.
inactive = Sdf.Layer.CreateAnonymous()
inactive.ImportFromString('''#usda 1.0
def Xform "Unused" (active = false) {
    asset file = @../unused.png@
}
''')
inactive.Export("inactive.usda")
pack("inactive.usdz", "inactive.usda")
spec = Sdf.Layer.CreateAnonymous()
spec.customLayerData = {"nested": {"image": Sdf.AssetPath("/tmp/unused.png")}}
spec.Export("metadata.usda")
pack("metadata.usdz", "metadata.usda")
with open("over.usdz", "wb") as output:
    output.truncate((32 << 20)+1)

# Self-generated 8x8 constant JPEG. No imaging package needed by tests.
import base64
jpg=base64.b64decode("/9j/4AAQSkZJRgABAQAAAQABAAD/2wBDAAEBAQEBAQEBAQEBAQECAgMCAgICAgQDAwIDBQQFBQUEBAQFBgcGBQUHBgQEBgkGBwgICAgIBQYJCgkICgcICAj/2wBDAQEBAQICAgQCAgQIBQQFCAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAgICAj/wAARCAAIAAgDAREAAhEBAxEB/8QAFAABAAAAAAAAAAAAAAAAAAAACf/EABQQAQAAAAAAAAAAAAAAAAAAAAD/xAAUAQEAAAAAAAAAAAAAAAAAAAAJ/8QAFBEBAAAAAAAAAAAAAAAAAAAAAP/aAAwDAQACEQMRAD8ANcyA13//2Q==")
def rgba_png(w,h):
    top=bytes([240,20,40,0,10,220,30,64])
    bottom=bytes([20,60,230,128,240,180,20,255])
    rows=b"".join(b"\x00"+(top if i<h//2 else bottom)*(w//2) for i in range(h))
    return (b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",w,h,8,6,0,0,0))+
            chunk(b"IDAT",zlib.compress(rows))+chunk(b"IEND",b""))
rgba=rgba_png(2,2)
asset.Set(Sdf.AssetPath("maps/mask.png"))
st=UsdShade.Shader.Define(textured,"/Paint/Coords")
st.CreateIdAttr("UsdPrimvarReader_float2")
st.CreateInput("varname",Sdf.ValueTypeNames.String).Set("st")
coords=st.CreateOutput("result",Sdf.ValueTypeNames.Float2)
texture.CreateInput("st",Sdf.ValueTypeNames.Float2).ConnectToSource(coords)
texture.CreateInput("wrapS",Sdf.ValueTypeNames.Token).Set("clamp")
texture.CreateInput("wrapT",Sdf.ValueTypeNames.Token).Set("clamp")
alpha=texture.CreateOutput("a",Sdf.ValueTypeNames.Float)
surface.CreateInput("opacity",Sdf.ValueTypeNames.Float).ConnectToSource(alpha)
other=UsdShade.Shader.Define(textured,"/Paint/Other")
other.CreateIdAttr("UsdUVTexture")
other.CreateInput("file",Sdf.ValueTypeNames.Asset).Set(Sdf.AssetPath("maps/flat.jpg"))
other.CreateInput("st",Sdf.ValueTypeNames.Float2).ConnectToSource(coords)
other.CreateInput("wrapS",Sdf.ValueTypeNames.Token).Set("repeat")
other.CreateInput("wrapT",Sdf.ValueTypeNames.Token).Set("clamp")
green=other.CreateOutput("g",Sdf.ValueTypeNames.Float)
surface.CreateInput("roughness",Sdf.ValueTypeNames.Float).ConnectToSource(green)
textured.GetRootLayer().Export("channels.usdc")

def channels(name, one, two):
    writer=Sdf.ZipFileWriter.CreateNew(name+".usdz")
    assert writer.AddFile("channels.usdc","channels.usdc")
    for file,data in [("mask.png",one),("flat.jpg",two)]:
        pathlib.Path(file).write_bytes(data)
        assert writer.AddFile(file,"maps/"+file)
    assert writer.Save()
channels("channels",rgba,jpg)
channels("corrupt",rgba[:45]+bytes([rgba[45]^1])+rgba[46:],jpg)
channels("brokenjpg",rgba,jpg[:20]+jpg[-2:])
channels("large",rgba_png(8200,2),jpg)
channels("wrongtype",jpg,rgba)
channels("sixteen",png[:8]+chunk(b"IHDR",struct.pack(">IIBBBBB",1,1,16,2,0,0,0))+
         chunk(b"IDAT",zlib.compress(bytes(7)))+chunk(b"IEND",b""),jpg)
big=rgba_png(2048,2048)
writer=Sdf.ZipFileWriter.CreateNew("total.usdz")
assert writer.AddFile("panel.usdc","panel.usdc")
pathlib.Path("big.png").write_bytes(big)
assert writer.AddFile("big.png","one.png") and writer.AddFile("big.png","two.png")
assert writer.Save()

# Adjacent quads with identical image bytes and different material networks.
pair=Usd.Stage.CreateInMemory()
UsdGeom.SetStageUpAxis(pair,"Y")
piece=UsdGeom.Mesh.Define(pair,"/Pair")
piece.CreateSubdivisionSchemeAttr("none")
piece.CreatePointsAttr([(-2,-1,0),(0,-1,0),(0,1,0),(-2,1,0),(2,-1,0),(2,1,0)])
piece.CreateFaceVertexCountsAttr([4,4])
piece.CreateFaceVertexIndicesAttr([0,1,2,3,1,4,5,2])
uvs=UsdGeom.PrimvarsAPI(piece)
uvs.CreatePrimvar("st",Sdf.ValueTypeNames.TexCoord2fArray,"faceVarying").Set(
    [(-.5,-.5),(1.5,-.5),(1.5,1.5),(-.5,1.5)]+[(0,0)]*4)
detail=uvs.CreatePrimvar("detail",Sdf.ValueTypeNames.TexCoord2fArray,"faceVarying")
# scale (2,1), rotate +90, translate (1,0) -> (1-y,2x).
detail.Set([(-.25,1.5),(-.25,-.5),(.75,-.5),(.75,1.5)])
detail.SetIndices([0,0,0,0,0,1,2,3])
api=UsdShade.MaterialBindingAPI.Apply(piece.GetPrim())
def shader(root,key,kind):
    sh=UsdShade.Shader.Define(pair,root+"/"+key)
    sh.CreateIdAttr(kind)
    return sh

def paint_group(key,face,var,wrapS,wrapT):
    root="/"+key
    mat=UsdShade.Material.Define(pair,root)
    ps=shader(root,"Surface","UsdPreviewSurface")
    mat.CreateSurfaceOutput().ConnectToSource(ps.CreateOutput("surface",Sdf.ValueTypeNames.Token))
    reader=shader(root,"Read","UsdPrimvarReader_float2")
    reader.CreateInput("varname",Sdf.ValueTypeNames.String).Set(var)
    coord=reader.CreateOutput("result",Sdf.ValueTypeNames.Float2)
    if var=="detail":
        tr=shader(root,"Transform","UsdTransform2d")
        tr.CreateInput("in",Sdf.ValueTypeNames.Float2).ConnectToSource(coord)
        tr.CreateInput("scale",Sdf.ValueTypeNames.Float2).Set((2,1))
        tr.CreateInput("rotation",Sdf.ValueTypeNames.Float).Set(90)
        tr.CreateInput("translation",Sdf.ValueTypeNames.Float2).Set((1,0))
        coord=tr.CreateOutput("result",Sdf.ValueTypeNames.Float2)
    tex=shader(root,"Texture","UsdUVTexture")
    tex.CreateInput("file",Sdf.ValueTypeNames.Asset).Set(Sdf.AssetPath("grid.png"))
    tex.CreateInput("st",Sdf.ValueTypeNames.Float2).ConnectToSource(coord)
    tex.CreateInput("wrapS",Sdf.ValueTypeNames.Token).Set(wrapS)
    tex.CreateInput("wrapT",Sdf.ValueTypeNames.Token).Set(wrapT)
    ps.CreateInput("diffuseColor",Sdf.ValueTypeNames.Color3f).ConnectToSource(
        tex.CreateOutput("rgb",Sdf.ValueTypeNames.Float3))
    sub=api.CreateMaterialBindSubset(key,[face])
    UsdShade.MaterialBindingAPI.Apply(sub.GetPrim()).Bind(mat)
    return sub,tex

pathlib.Path("grid.png").write_bytes(rgba)
def save_pair(name):
    pair.GetRootLayer().Export("pair.usdc")
    writer=Sdf.ZipFileWriter.CreateNew(name+".usdz")
    assert writer.AddFile("pair.usdc","pair.usdc")
    assert writer.AddFile("grid.png","grid.png")
    assert writer.Save()

left,lt=paint_group("Left",0,"st","repeat","clamp")
save_pair("unbound")
right,rt=paint_group("Right",1,"detail","mirror","black")
api.SetMaterialBindSubsetsFamilyType("partition")
save_pair("pair")
UsdGeom.SetStageMetersPerUnit(pair,.5)
pathlib.Path("grid.png").write_bytes(rgba_png(8,4))
save_pair("density")
pathlib.Path("grid.png").write_bytes(rgba)
pair.ClearMetadata("metersPerUnit")
base_uv=uvs.GetPrimvar("st")
saved=base_uv.Get()
base_uv.Set([(0,0),(.5,0),(.5,1),(0,1),(.5,0),(1,0),(1,1),(.5,1)])
save_pair("split")
base_uv.Set([(0,0),(.2,0),(.2,1),(0,1),(.2,0),(1,0),(1,1),(.2,1)])
save_pair("heat")
base_uv.Set([(0,0),(1,0),(1,1),(0,1)]*2)
save_pair("stack")
base_uv.Set(saved)
right.GetIndicesAttr().Set([0])
save_pair("overlap")
right.GetIndicesAttr().Set([2])
save_pair("badindex")
right.GetIndicesAttr().Set([])
save_pair("gap")
right.GetIndicesAttr().Set([1])
rt.GetInput("wrapS").Set("useMetadata")
save_pair("ambiguous")
rt.GetInput("wrapS").Set("mirror")
pair.GetAttributeAtPath("/Right/Transform.inputs:rotation").Set(0,1)
save_pair("dynamic")
pair.GetAttributeAtPath("/Right/Transform.inputs:rotation").ClearAtTime(1)
extra=shader("/Right","Second","UsdTransform2d")
extra.CreateInput("in",Sdf.ValueTypeNames.Float2).ConnectToSource(
    UsdShade.Shader.Get(pair,"/Right/Transform").GetOutput("result"))
rt.GetInput("st").ConnectToSource(extra.CreateOutput("result",Sdf.ValueTypeNames.Float2))
save_pair("indirect")

# Mirrored proxy sits just in front of Base, with a closer hidden proxy.
textured.SetStartTimeCode(0)
textured.SetEndTimeCode(1)
copy=textured.GetPrimAtPath("/Copy1")
copy.GetAttribute("xformOp:scale").Set((-1,1,1))
move=copy.GetAttribute("xformOp:translate")
move.Set((2,-.0001,0),0)
move.Set((5,-.0001,0),1)
textured.GetPrimAtPath("/Copy3").GetAttribute("xformOp:translate").Set((0,-.01,0))
textured.GetRootLayer().Export("channels.usdc")
channels("pick",rgba,jpg)
