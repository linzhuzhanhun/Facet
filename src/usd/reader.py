"""Isolated Linux worker. Only trusted usd-core installations are supported."""
import binascii
import ctypes as ct
import errno
import io
import math
import os
import resource
import struct
import sys
import tempfile

LIMIT, EXTERNAL, INVALID, GUARD, EMPTY = range(10, 15)
UNSUPPORTED_CURVE = 16
MAX = 500000

def require(ok, status=INVALID):
    if not ok:
        raise SystemExit(status)

def restrict(names):
    """Apply to all OpenUSD threads. Fail closed if TSYNC is unavailable."""
    lib = ct.CDLL("libseccomp.so.2")
    lib.seccomp_init.restype = ct.c_void_p
    ctx = ct.c_void_p(lib.seccomp_init(0x7fff0000))
    require(ctx and lib.seccomp_attr_set(ctx, 4, 1) == 0, GUARD)
    for name in names.split():
        nr = lib.seccomp_syscall_resolve_name(name)
        if nr >= 0:
            require(lib.seccomp_rule_add(ctx, 0x50000 | errno.EPERM, nr, 0) == 0, GUARD)
    require(lib.seccomp_load(ctx) == 0, GUARD)
    lib.seccomp_release(ctx)

def setup():
    for kind, value in ((resource.RLIMIT_AS, 2 << 30), (resource.RLIMIT_CPU, 18),
                        (resource.RLIMIT_FSIZE, 64 << 20), (resource.RLIMIT_CORE, 0)):
        resource.setrlimit(kind, (value, value))
    os.chdir("/")
    restrict(b"socket socketpair connect execve execveat io_uring_setup")

PACKAGE = 18
package_rows = []

def package_check(ok):
    require(ok, PACKAGE)

def read_package(data, payload=None):
    """Strict single-layer subset. No extraction, decompression or package resolver."""
    size = len(data)
    package_check(size >= 22)
    sig, disk, start, here, count, length, directory, comment = struct.unpack_from(
        "<4s4H2IH", data, size-22)
    package_check(sig == b"PK\x05\x06" and disk == start == comment == 0 and here == count
                  and directory + length == size-22 and count > 0)
    require(count <= 128, LIMIT)
    pos, local = directory, 0
    root = None
    names = set()
    images = set()
    rows = []
    for index in range(count):
        package_check(pos+46 <= size-22 and local+30 <= directory)
        fields = struct.unpack_from("<4s6H3I5H2I", data, pos)
        magic, made, version, flags, method, stamp, date, crc, packed, raw = fields[:10]
        n, extra, note, volume, internal, attrs, offset = fields[10:]
        package_check(magic == b"PK\x01\x02" and version in (10, 20) and flags in (0, 2048)
                      and method == volume == note == 0 and packed == raw and raw > 0
                      and offset == local and 0 < n <= 192 and extra <= 128
                      and not (attrs & 0x418) and (attrs >> 16) & 0o170000 in (0, 0o100000))
        pos += 46
        package_check(pos+n+extra <= size-22)
        name = data[pos:pos+n]
        pad = data[pos+n:pos+n+extra]
        pos += n+extra
        # OpenUSD's zero alignment extra field. Reject ZIP64, Unicode aliases,
        # encryption and all other extra field interpretations.
        if pad:
            package_check(len(pad) >= 4 and struct.unpack_from("<HH", pad) == (0x1986, len(pad)-4)
                          and not any(pad[4:]))
        header = struct.unpack_from("<4s5H3I2H", data, local)
        package_check(header == (b"PK\x03\x04", *fields[2:10], n, extra))
        body = local+30+n+extra
        package_check(body % 64 == 0 and body+raw <= directory
                      and data[local+30:body] == name+pad)
        entry = memoryview(data)[body:body+raw]
        package_check(binascii.crc32(entry) == crc)
        local = body+raw
        package_check(all(c in b"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.- /" for c in name))
        path = name.decode("ascii")
        parts = path.split("/")
        package_check(len(parts) <= 12 and all(p and p[0] not in ". " and p[-1] not in ". " for p in parts))
        package_check(path.lower() not in names)
        names.add(path.lower())
        if index == 0:
            package_check(len(parts) == 1 and path.endswith((".usd", ".usda", ".usdc")))
            root = bytes(entry)
            package_check((not path.endswith(".usdc") or root.startswith(b"PXR-USDC"))
                          and (not path.endswith(".usda") or root.startswith(b"#usda 1.0")))
        else:
            require(raw <= 16 << 20, LIMIT)
            # Keep verified payloads in memory only.
            if path.lower().endswith(".png"):
                package_check(entry[:8] == b"\x89PNG\r\n\x1a\n" and entry[12:16] == b"IHDR"
                              and entry[-8:] == b"IEND\xaeB\x60\x82")
            else:
                package_check(path.lower().endswith((".jpg", ".jpeg"))
                              and entry[:3] == b"\xff\xd8\xff" and entry[-2:] == b"\xff\xd9")
            images.add(path)
            if payload is not None:
                payload[path] = bytes(entry)
        rows.append(f"{path}  ({raw} B)")
    package_check(pos == size-22 and local == directory)
    # File/directory aliases are ambiguous even if no paths are extracted.
    for name in names:
        parts = name.split("/")
        package_check(all("/".join(parts[:i]) not in names for i in range(1, len(parts))))
    return root, images, rows

IMAGE_BAD, IMAGE_TYPE = 19, 20
blobs = {}
links = []

def png_stream(data):
    """Check chunk framing and CRCs, exclude profiles/text before libpng."""
    pos, count = 8, 0
    result = bytearray(data[:8])
    while pos < len(data):
        count += 1
        require(count <= 4096, LIMIT)
        require(pos+12 <= len(data), IMAGE_BAD)
        length, tag = struct.unpack_from(">I4s", data, pos)
        end = pos+12+length
        require(end <= len(data) and binascii.crc32(data[pos+4:end-4]) ==
                struct.unpack_from(">I", data, end-4)[0], IMAGE_BAD)
        if pos == 8:
            require(tag == b"IHDR" and length == 13, IMAGE_BAD)
            w, h = struct.unpack_from(">II", data, pos+8)
            require(0 < w <= 8192 and 0 < h <= 8192 and w*h <= 4194304, LIMIT)
        require(tag not in (b"acTL", b"fcTL", b"fdAT"), IMAGE_TYPE)
        if tag in (b"IHDR", b"PLTE", b"tRNS", b"IDAT", b"IEND"):
            result.extend(data[pos:end])
        else:
            require(tag[0] & 32, IMAGE_TYPE)
        if tag == b"IEND":
            require(not length and end == len(data), IMAGE_BAD)
        pos = end
    return bytes(result)

def send_images():
    # All paths, all headers and the aggregate budget are checked before pixels.
    count = len(blobs)
    send("III", count, len(links), bool(codec))
    if codec:
        headers = []
        total = 0
        for name, data in blobs.items():
            png = name.lower().endswith(".png")
            if png:
                data = png_stream(data)
            meta = (ct.c_uint*3)()
            code = codec(png, data, len(data), meta, None, 0)
            require(not code, code)
            w, h, alpha = meta
            total += w*h
            require(total <= 6*1024*1024, LIMIT)
            headers.append((png, data, w, h, alpha))
        for png, data, w, h, alpha in headers:
            pixels = (ct.c_ubyte*(w*h*4))()
            code = codec(png, data, len(data), meta, pixels, len(pixels))
            require(not code and tuple(meta) == (w,h,alpha), code or IMAGE_BAD)
            send("III", w,h,alpha)
            output.write(pixels)
            del pixels
    for index,channel,mesh,group,reason,slot,u,v,matrix in links:
        send("III", index, channel, len(mesh))
        output.write(mesh)
        send("5I6d",group,reason,slot,u,v,*matrix)
    blobs.clear()

def image_name(value, images):
    require(isinstance(value, Sdf.AssetPath), EXTERNAL)
    path = value.path
    require(getattr(value, "authoredPath", path) == path, EXTERNAL)
    if path.startswith("./"):
        path = path[2:]
    if path not in images:
        require(path and all(c in "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.- /" for c in path)
                and all(p and not p.startswith(".") for p in path.split("/")),EXTERNAL)
        raise SystemExit(MISSING)
    return path

SUBSET, MISSING = 21, 22
plans = {}
wraps = ("repeat", "clamp", "mirror", "black")
# Reason codes: 0 valid, 1 unknown chain, 2 wrap, 3 UV, 4 unbound, 5 unsupported material.
identity = (1.,0.,0.,1.,0.,0.)

def static_input(prim, key, default, types):
    attr = prim.GetAttribute("inputs:"+key)
    if not attr:
        return default
    if attr.GetConnections() or attr.GetNumTimeSamples() or str(attr.GetTypeName()) not in types:
        return None
    return attr.Get()

def connection(attr):
    if not attr or attr.GetNumTimeSamples():
        return None
    targets = attr.GetConnections()
    return attr.GetPrim().GetStage().GetAttributeAtPath(targets[0]) if len(targets)==1 else None

def shader_id(prim):
    if prim.GetTypeName() != "Shader":
        return None
    attr = prim.GetAttribute("info:id")
    return attr.Get() if attr and not attr.GetNumTimeSamples() and not attr.GetConnections() else None

def mapping(prim, shader, plan):
    matrix = identity
    desc = ""
    def fail(reason):
        return (reason,0,0,0,identity,desc)
    source = connection(shader.GetAttribute("inputs:st"))
    if not source or source.GetName() != "outputs:result" or str(source.GetTypeName())!="float2":
        return fail(1)
    node = source.GetPrim()
    if shader_id(node) == "UsdTransform2d":
        scale = static_input(node,"scale",(1.,1.),("float2",))
        rotation = static_input(node,"rotation",0.,("float",))
        shift = static_input(node,"translation",(0.,0.),("float2",))
        if scale is None or rotation is None or shift is None:
            return fail(1)
        if not all(math.isfinite(v) and abs(v)<=1e5 for v in (*scale,rotation,*shift)):
            return fail(1)
        a = math.radians(rotation)
        c,s = math.cos(a),math.sin(a)
        matrix = (c*scale[0],-s*scale[1],s*scale[0],c*scale[1],*shift)
        desc = f" S({scale[0]:g},{scale[1]:g}) R({rotation:g}) T({shift[0]:g},{shift[1]:g})"
        source = connection(node.GetAttribute("inputs:in"))
        if not source or source.GetName() != "outputs:result" or str(source.GetTypeName())!="float2":
            return fail(1)
        node = source.GetPrim()
    if shader_id(node) != "UsdPrimvarReader_float2":
        return fail(1)
    name = static_input(node,"varname",None,("string","token"))
    if not name or len(name)>64 or not name.isascii() or not name.isidentifier():
        return fail(3)
    u,v = [static_input(shader,k,None,("token",)) for k in ("wrapS","wrapT")]
    desc = f"  UV:{name} {u if u in wraps else '?'}/{v if v in wraps else '?'}"+desc
    if u not in wraps or v not in wraps:
        return fail(2)
    pv = UsdGeom.PrimvarsAPI(prim).GetPrimvar(name)
    if (not pv or not pv.HasValue() or pv.GetAttr().GetConnections() or pv.GetElementSize()!=1
            or str(pv.GetTypeName()) not in ("texCoord2f[]","float2[]")
            or (pv.IsIndexed() and pv.GetIndicesAttr().GetConnections())):
        return fail(3)
    if name!="st":
        if plan["alternate"] not in (None,name):
            return fail(3)
        plan["alternate"]=name
    return (0,int(name!="st"),wraps.index(u),wraps.index(v),matrix,desc)

def mesh_groups(prim):
    api=UsdShade.MaterialBindingAPI(prim)
    subsets=api.GetMaterialBindSubsets()
    if not subsets:
        return [],[(0,prim)]
    family=api.GetMaterialBindSubsetsFamilyType()
    require(family in ("partition","nonOverlapping"),SUBSET)
    attr=UsdGeom.Mesh(prim).GetFaceVertexCountsAttr()
    require(not attr.GetNumTimeSamples() and not attr.GetConnections(),SUBSET)
    faces=attr.Get()
    require(faces is not None and len(faces)<=MAX//3 and len(subsets)<=256,LIMIT)
    groups=[0]*len(faces)
    targets=[]
    for index,sub in enumerate(subsets,1):
        indices=sub.GetIndicesAttr()
        require(sub.GetElementTypeAttr().Get()=="face" and not indices.GetNumTimeSamples()
                and not indices.GetConnections(),SUBSET)
        ids=indices.Get()
        require(ids is not None and len(ids)<=len(groups),SUBSET)
        for face in ids:
            require(0<=face<len(groups) and not groups[face],SUBSET)
            groups[face]=index
        if len(ids):
            targets.append((index,sub.GetPrim()))
    if 0 in groups:
        require(family!="partition",SUBSET)
        targets.insert(0,(0,prim))
    return groups,targets

def bindings(stage, images):
    rows=[]
    total=0
    for i,prim in enumerate(stage.Traverse(Usd.TraverseInstanceProxies())):
        require(i<10000,LIMIT)
        if not prim.IsA(UsdGeom.Mesh):
            continue
        groups,targets=mesh_groups(prim)
        total+=len(groups)
        require(total<=MAX//3,LIMIT)
        path=str(prim.GetPath())
        plan=plans[path]={"groups":groups,"alternate":None}
        for group,target in targets:
            material,rel=UsdShade.MaterialBindingAPI(target).ComputeBoundMaterial()
            before=len(rows)
            def record(row,index=127,channel=0,params=None):
                reason,slot,u,v,matrix,desc=params or (4 if not material and not rel else 5,0,0,0,identity,"")
                line=f"{target.GetPath()}  {row}{desc}"
                if material:
                    line+="  "+str(material.GetPath())
                require(len(rows)<256 and len(line.encode())<=1536,LIMIT)
                rows.append(line)
                links.append((index,channel,path.encode(),group,reason,slot,u,v,matrix))
            out=connection(material.GetPrim().GetAttribute("outputs:surface")) if material else None
            if out and out.GetName()=="outputs:surface" and shader_id(out.GetPrim())=="UsdPreviewSurface":
                for key in ("diffuseColor","normal","metallic","roughness","opacity","emissiveColor","occlusion"):
                    attr=out.GetPrim().GetAttribute("inputs:"+key)
                    if not attr or not attr.GetConnections():
                        continue
                    tex=connection(attr)
                    if (not tex or tex.GetName() not in ("outputs:rgb","outputs:r","outputs:g","outputs:b","outputs:a")
                            or shader_id(tex.GetPrim())!="UsdUVTexture"):
                        record(key+" [unsupported]")
                        continue
                    shader=tex.GetPrim()
                    file=shader.GetAttribute("inputs:file")
                    stack=file.GetPropertyStack() if file else []
                    if not stack or file.GetConnections():
                        record(key+" [missing file]")
                        continue
                    require(stack[0].layer==stage.GetRootLayer(),EXTERNAL)
                    name=image_name(stack[0].default,images)
                    channel=("rgb","r","g","b","a").index(tex.GetBaseName())
                    record(f"{key} <- {name} [{tex.GetBaseName()}]",list(blobs).index(name),channel,
                           mapping(prim,shader,plan))
            if len(rows)==before:
                record("[unbound]" if not material and not rel else "[no supported texture]")
    return rows

def load():
    global package_rows
    # The caller passes only a regular file on stdin. Never give USD its name,
    # directory, format arguments or a package identifier.
    data = sys.stdin.buffer.read((32 << 20) + 1)
    require(len(data) <= 32 << 20, LIMIT)
    images = set()
    if packaged:
        data, images, package_rows = read_package(data, blobs)
    binary = data.startswith(b"PXR-USDC")
    require(binary or data.startswith(b"#usda 1.0"))
    warm = Usd.Stage.CreateInMemory()
    UsdGeom.Mesh.Define(warm, "/Warm").GetSubdivisionSchemeAttr().Get()
    with tempfile.NamedTemporaryFile(dir="/tmp", suffix=".usdc" if binary else ".usda") as f:
        f.write(data)
        f.flush()
        # Native single-layer parsing only, no stage composition.
        layer = Sdf.Layer.OpenAsAnonymous(f.name)
    del data
    require(layer)
    restrict(b"open openat openat2 creat open_by_handle_at")
    # Verify enforcement before any composition; fail closed on an incompatible host.
    try:
        os.close(os.open("/dev/null", os.O_RDONLY))
    except OSError as err:
        require(err.errno == errno.EPERM, GUARD)
    else:
        raise SystemExit(GUARD)
    require(not layer.subLayerPaths and not any(layer.GetCompositionAssetDependencies())
            and not layer.GetExternalAssetDependencies(), EXTERNAL)
    # Also check inactive specs: stage traversal alone does not visit them.
    def metadata(value, depth=0):
        require(depth <= 32, LIMIT)
        require(not isinstance(value, (Sdf.AssetPath, Sdf.AssetPathArray)), EXTERNAL)
        if isinstance(value, dict):
            for child in value.values():
                metadata(child, depth+1)

    if packaged:
        metadata(layer.customLayerData)
    def inspect(path):
        spec = layer.GetObjectAtPath(path)
        if isinstance(spec, Sdf.AttributeSpec):
            if str(spec.typeName) in ("asset", "asset[]"):
                require(packaged and str(spec.typeName) == "asset" and spec.name == "inputs:file"
                        and spec.owner.typeName == "Shader" and spec.owner.attributes.get("info:id")
                        and spec.owner.attributes["info:id"].default == "UsdUVTexture"
                        and not layer.ListTimeSamplesForPath(path) and not spec.HasInfo("connectionPaths"), EXTERNAL)
                image_name(spec.default, images)
        if spec:
            if packaged:
                for key in ("assetInfo", "customData", "renderSettingsPrimPath"):
                    if spec.HasInfo(key):
                        metadata(spec.GetInfo(key))
            require(not any(spec.HasInfo(k) for k in ("clips", "clipSets", "payload")), EXTERNAL)
    layer.Traverse(Sdf.Path.absoluteRootPath, inspect)
    stage = Usd.Stage.Open(layer, Usd.Stage.LoadNone)
    require(stage and not stage.GetCompositionErrors(), EXTERNAL)
    if packaged and images:
        package_rows.extend(bindings(stage, images))
    return stage

def send(fmt, *values):
    output.write(struct.pack("<" + fmt, *values))

def channel(attr, scope, dims, size, time, indices=None):
    if not attr or not attr.HasAuthoredValue():
        return None
    require(not attr.GetConnections())
    data = attr.Get(time)
    require(data is not None and scope in size)
    require(len(data) <= MAX, LIMIT)
    if indices is None:
        require(len(data) == size[scope])
    else:
        require(len(indices) == size[scope])
    def get(face, corner, vertex):
        i = (corner if scope == "faceVarying" else face if scope == "uniform"
             else 0 if scope == "constant" else vertex)
        if indices is not None:
            i = indices[i]
        require(0 <= i < len(data))
        v = data[i]
        require(len(v) == dims and all(math.isfinite(x) for x in v))
        return v
    return get

def primvar(prim, name, dims, size, time):
    pv = UsdGeom.PrimvarsAPI(prim).FindPrimvarWithInheritance(name)
    if not pv or not pv.HasValue():
        return None
    require(pv.GetElementSize() == 1)
    ids = pv.GetIndices(time) if pv.IsIndexed() else None
    return channel(pv.GetAttr(), pv.GetInterpolation(), dims, size, time, ids)

def axis(v, up):
    return (v[0], v[2], -v[1]) if up == 2 else tuple(v)

def mesh_data(prim, matrix, up, remaining, time):
    mesh = UsdGeom.Mesh(prim)
    points = mesh.GetPointsAttr().Get(time)
    counts = mesh.GetFaceVertexCountsAttr().Get(time)
    ids = mesh.GetFaceVertexIndicesAttr().Get(time)
    if all(a is not None and len(a)==0 for a in (points, counts, ids)):
        send("III", 0, 0, 0)
        return 0
    require(points and counts and ids and not mesh.GetHoleIndicesAttr().Get(time))
    require(len(ids) <= remaining and len(points) <= MAX and len(counts) <= MAX//3, LIMIT)
    require(sum(counts) == len(ids) and all(3 <= n <= 128 for n in counts))
    require(all(0 <= i < len(points) for i in ids))
    size = dict(constant=1, uniform=len(counts), vertex=len(points),
                varying=len(points), faceVarying=len(ids))
    normal = primvar(prim, "normals", 3, size, time)
    if normal is None:
        normal = channel(mesh.GetNormalsAttr(), mesh.GetNormalsInterpolation(), 3, size, time)
    uv = primvar(prim, "st", 2, size, time)
    plan=plans.get(str(prim.GetPath()),{})
    groups=plan.get("groups")
    if groups:
        require(len(groups)==len(counts),SUBSET)
    extra=primvar(prim,plan["alternate"],2,size,time) if plan.get("alternate") else None
    color = primvar(prim, "displayColor", 3, size, time)
    det = matrix.GetDeterminant()
    require(math.isfinite(det) and det != 0 and
            all(matrix[i][3] == (1 if i == 3 else 0) for i in range(4)))
    inverse = matrix.GetInverse().GetTranspose()
    reverse = (mesh.GetOrientationAttr().Get(time) == "leftHanded") != (det < 0)
    flags = int(bool(normal)) + 2*bool(uv) + 4*bool(color)
    flags |= 8*bool(groups) | 16*bool(extra)
    send("III", len(counts), flags, int(mesh.GetSubdivisionSchemeAttr().Get(time) != "none"))
    offset = 0
    for face, n in enumerate(counts):
        send("I", n)
        if groups:
            send("I",groups[face])
        for j in (reversed(range(n)) if reverse else range(n)):
            corner = offset+j
            v = ids[corner]
            args = face, corner, v
            p = axis(matrix.Transform(Gf.Vec3d(points[v])), up)
            norm = (0., 0., 0.)
            if normal:
                q = inverse.TransformDir(Gf.Vec3d(*normal(*args)))
                length = q.GetLength()
                require(math.isfinite(length) and length > 0)
                norm = axis(q / length, up)
            st = uv(*args) if uv else (0., 0.)
            rgb = color(*args) if color else (.35, .6, .75)
            # Display linear RGB as sRGB. No material or colour-management graph.
            def encode(x):
                x = min(1., max(0., x))
                return round(255*(12.92*x if x <= .0031308 else 1.055*x**(1/2.4)-.055))
            send("3d5f3B", *p, *norm, *st, *(encode(x) for x in rgb))
            if extra:
                send("2f",*extra(*args))
        offset += n
    return len(ids)

def effects(prim, kind, matrix, up, remaining, time):
    schema = UsdGeom.Points(prim) if kind == 2 else UsdGeom.BasisCurves(prim)
    points = schema.GetPointsAttr().Get(time)
    require(points is not None)
    require(len(points) <= remaining, LIMIT)
    send("I", len(points))
    if kind == 2:
        ids = schema.GetIdsAttr().Get(time)
        require(ids is None or len(ids) == len(points))
    else:
        counts = schema.GetCurveVertexCountsAttr().Get(time)
        require(counts is not None and len(counts) <= len(points)//2)
        require(all(n >= 2 for n in counts) and sum(counts) == len(points))
        send("II", len(counts), int(schema.GetWrapAttr().Get(time) == "periodic"))
        for n in counts:
            send("I", n)
    for v in points:
        send("3d", *axis(matrix.Transform(Gf.Vec3d(v)), up))
    return len(points)

def export(stage, time, animated):
    up = 0
    if stage.HasAuthoredMetadata("upAxis"):
        up = {"Y": 1, "Z": 2}[UsdGeom.GetStageUpAxis(stage)]
    meters = 0.
    if stage.HasAuthoredMetadata("metersPerUnit"):
        meters = UsdGeom.GetStageMetersPerUnit(stage)
        require(math.isfinite(meters) and meters > 0)
    send("4sId", b"FUS2", up, meters)
    cache = UsdGeom.XformCache(time)
    nodes = instances = paths = skipped = hidden = corners = 0
    for prim in stage.Traverse(Usd.TraverseInstanceProxies()):
        nodes += 1
        instances += int(prim.IsInstance())
        path = str(prim.GetPath()).encode()
        paths += len(path)
        require(nodes <= 10000 and instances <= 4096 and path.count(b"/") <= 64
                and len(path) <= 1024 and paths <= 1048576, LIMIT)
        image = UsdGeom.Imageable(prim)
        invisible = image and image.ComputeVisibility(time) == UsdGeom.Tokens.invisible
        kind = 1 if prim.IsA(UsdGeom.Mesh) else 2 if prim.IsA(UsdGeom.Points) else 0
        if prim.IsA(UsdGeom.BasisCurves):
            curves = UsdGeom.BasisCurves(prim)
            require(curves.GetTypeAttr().Get(time) == "linear" and
                    curves.GetWrapAttr().Get(time) in ("periodic", "nonperiodic"), UNSUPPORTED_CURVE)
            kind = 3
        draw = 0 if invisible else kind
        if prim.IsA(UsdGeom.Mesh) and invisible:
            hidden += 1
        if prim.GetTypeName() not in ("", "Scope", "Xform", "Mesh", "Points", "BasisCurves"):
            skipped += 1
        send("II", len(path), int(draw))
        output.write(path)
        if draw in (2, 3):
            corners += effects(prim, draw, cache.GetLocalToWorldTransform(prim), up, MAX-corners, time)
        elif draw:
            corners += mesh_data(prim, cache.GetLocalToWorldTransform(prim), up, MAX-corners, time)
    require(corners or animated, EMPTY)
    send("IIII", 0, instances, skipped, hidden)

def timeline(stage):
    stamps = set()
    nodes = values = meshes = 0
    for prim in stage.Traverse(Usd.TraverseInstanceProxies()):
        nodes += 1
        meshes += int(prim.GetTypeName() in ("Mesh", "Points", "BasisCurves"))
        require(nodes <= 10000 and prim.GetPath().pathElementCount <= 64, LIMIT)
        for attr in prim.GetAuthoredAttributes():
            name = attr.GetName()
            alt=plans.get(str(prim.GetPath()),{}).get("alternate")
            if not ((alt and name in ("primvars:"+alt,"primvars:"+alt+":indices")) or name.startswith(("xformOp:", "primvars:st", "primvars:normals", "primvars:displayColor"))
                    or name in ("ids", "curveVertexCounts", "points", "faceVertexIndices", "faceVertexCounts", "normals",
                                "visibility", "holeIndices", "xformOpOrder")):
                continue
            values += attr.GetNumTimeSamples()
            require(values <= 500000, LIMIT)
            stamps.update(attr.GetTimeSamples())
            require(len(stamps) <= 50000, LIMIT)
    require(meshes, EMPTY)
    rate = stage.GetTimeCodesPerSecond()
    begin = stage.GetStartTimeCode() if stage.HasAuthoredMetadata("startTimeCode") else min(stamps, default=0.)
    end = stage.GetEndTimeCode() if stage.HasAuthoredMetadata("endTimeCode") else max(stamps, default=begin)
    require(0 < rate <= 1e6 and begin <= end and
            all(math.isfinite(x) and abs(x) <= 1e10 for x in (stamps | {begin, end})))
    keys = sorted(t for t in stamps if begin <= t <= end)
    send("dddII", begin, end, rate, len(keys), bool(stamps))
    send(str(len(keys)) + "d", *keys)
    return begin, end, bool(stamps)

def reply(code=0):
    data = output.getbuffer() if not code else b""
    require(len(data) <= 32 << 20, LIMIT)
    sys.stdout.buffer.write(struct.pack("<II", code, len(data)))
    sys.stdout.buffer.write(data)
    sys.stdout.buffer.flush()

def serve(stage):
    global output
    output = io.BytesIO()
    begin, end, animated = timeline(stage)
    if packaged:
        send("I", len(package_rows))
        for row in package_rows:
            raw = row.encode()
            send("I", len(raw))
            output.write(raw)
        send_images()
    reply()
    while True:
        request = bytearray()
        while len(request) != 8:
            chunk = os.read(1, 8 - len(request))  # inherited local socket pair
            if not chunk:
                return
            request.extend(chunk)
        t, = struct.unpack("<d", request)
        require(begin <= t <= end)
        output = io.BytesIO()
        try:
            export(stage, Usd.TimeCode(t) if animated else Usd.TimeCode.Default(), animated)
        except SystemExit as exc:
            reply(exc.code)
        except (ValueError, TypeError, RuntimeError, OverflowError, IndexError):
            reply(INVALID)
        else:
            reply()
        output = None

if __name__ == "__main__":
    try:
        setup()
        from pxr import Sdf, Usd, UsdGeom, Gf
        packaged = sys.argv[1:2] == ["usdz"]
        codec = None
        if packaged and len(sys.argv)==3:
            # Absolute build-time path from the trusted launcher, never package data.
            codec = ct.CDLL(sys.argv[2]).facet_pixels
            codec.argtypes = (ct.c_int, ct.c_char_p, ct.c_size_t, ct.POINTER(ct.c_uint), ct.c_void_p, ct.c_size_t)
            codec.restype = ct.c_int
        if packaged:
            from pxr import UsdShade
        serve(load())
    except SystemExit as exc:
        reply(exc.code)
    except MemoryError:
        reply(LIMIT)
    except Exception:
        reply(INVALID)
