#include "model.h"
#include <filesystem>
#include <cctype>
#include <Standard_Version.hxx>
#if OCC_VERSION_MAJOR != 7 || OCC_VERSION_MINOR < 8
#error FACET_OCCT requires OCCT 7.8 or 7.9
#endif
#include <STEPCAFControl_Reader.hxx>
#include <STEPConstruct_ExternRefs.hxx>
#include <IGESCAFControl_Reader.hxx>
#include <XCAFDoc_DocumentTool.hxx>
#include <XCAFDoc_ColorTool.hxx>
#include <XCAFDoc_ShapeTool.hxx>
#include <TDocStd_Document.hxx>
#include <TDataStd_Name.hxx>
#include <TDF_Tool.hxx>
#include <map>
#include <Quantity_Color.hxx>
#include <IGESControl_Reader.hxx>
#include <IGESData_IGESModel.hxx>
#include <BRepBndLib.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Tool.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <Poly_Triangulation.hxx>
#include <UnitsMethods.hxx>

namespace cad {
namespace {
constexpr int maxFaces=50000,maxRoots=4096;
void roots(XSControl_Reader& reader,Model& m) {
    m.roots=reader.NbRootsForTransfer();
    if (m.roots>maxRoots) throw Error(Problem::Limit);
    if (m.roots<=0) throw Error(Problem::Transfer);
}
void read(const std::string& file,bool step,Model& m,const Handle(TDocStd_Document)& doc) {
    if (step) {
        STEPCAFControl_Reader caf;
        caf.SetColorMode(true);
        caf.SetNameMode(true);
        caf.SetGDTMode(false);
        caf.SetMatMode(false);
        caf.SetViewMode(false);
        if (caf.ReadFile(file.c_str())!=IFSelect_RetDone) throw Error(Problem::Read);
        auto& reader=caf.ChangeReader();
        STEPConstruct_ExternRefs refs(reader.WS());
        refs.LoadExternRefs();
        if (refs.NbExternRefs()) throw Error(Problem::External);
        roots(reader,m);
        reader.SetSystemLengthUnit(1.0);
        TColStd_SequenceOfAsciiString lengths,angles,solidAngles;
        reader.FileUnits(lengths,angles,solidAngles);
        if (lengths.Length()==1) m.sourceUnit=lengths.Value(1).ToCString();
        else if (lengths.Length()>1) m.sourceUnit="mixed";
        m.format="STEP";
        if (!caf.Transfer(doc)) throw Error(Problem::Transfer);
        m.transferred=reader.NbShapes();
        return;
    }
    IGESCAFControl_Reader reader;
    reader.SetColorMode(true);
    reader.SetNameMode(true);
    if (reader.ReadFile(file.c_str())!=IFSelect_RetDone || reader.IGESModel().IsNull())
        throw Error(Problem::Read);
    const auto& global=reader.IGESModel()->GlobalSection();
    if (std::abs(global.CascadeUnit()-1.)>1e-9 || std::abs(UnitsMethods::GetCasCadeLengthUnit()-1.)>1e-9)
        throw Error(Problem::Transfer);
    auto name=global.UnitName();
    if (!name.IsNull()) m.sourceUnit=name->ToCString();
    m.format="IGES";
    roots(reader,m);
    if (!reader.Transfer(doc)) throw Error(Problem::Transfer);
    m.transferred=reader.NbShapes();
}
int count(const TopoDS_Shape& shape,TopAbs_ShapeEnum type) {
    int n=0;
    for (TopExp_Explorer it(shape,type);it.More();it.Next())
        if (++n>maxFaces) throw Error(Problem::Limit);
    return n;
}
int color(const TDF_Label& label) {
    Quantity_Color c;
    if (label.IsNull() || !(XCAFDoc_ColorTool::GetColor(label,XCAFDoc_ColorSurf,c) ||
                           XCAFDoc_ColorTool::GetColor(label,XCAFDoc_ColorGen,c))) return -1;
    double r,g,b;
    c.Values(r,g,b,Quantity_TOC_sRGB);
    auto byte=[](double f) {return int(std::round(std::clamp(f,0.,1.)*255));};
    return (byte(r)<<16)|(byte(g)<<8)|byte(b);
}
std::string name(const TDF_Label& l,bool& warning) {
    Handle(TDataStd_Name) n;
    if (!l.FindAttribute(TDataStd_Name::GetID(),n)) return {};
    auto& text=n->Get();
    if (text.Length()>256) {warning=true;return {};}
    std::string s(text.LengthOfCString()+1,0);
    char* data=s.data();
    int len=text.ToUTF8CString(data);
    s.resize(len);
    for (char& c:s) if (static_cast<unsigned char>(c)<32) c=' ';
    if (s.rfind("=>",0)==0) return {};
    return s;
}
void triangulate(const TopoDS_Shape& shape,Part& m,const TDF_Label& definition,
                 const Handle(XCAFDoc_ShapeTool)& tool,size_t& nodes,size_t& triangles) {
    auto& data=m.mesh;
    data.faces=count(shape,TopAbs_FACE);
    if (!data.faces) throw Error(Problem::Transfer);
    m.solids=count(shape,TopAbs_SOLID);
    m.shells=count(shape,TopAbs_SHELL);
    Bnd_Box box;
    BRepBndLib::AddOptimal(shape,box,false,false);
    if (box.IsVoid() || box.IsOpen()) throw Error(Problem::Mesh);
    box.Get(m.low[0],m.low[1],m.low[2],m.high[0],m.high[1],m.high[2]);
    double span=0;
    for (int k=0;k<3;++k) {
        if (!(std::abs(m.low[k])<=1e9 && std::abs(m.high[k])<=1e9)) throw Error(Problem::Limit);
        span=std::max(span,m.high[k]-m.low[k]);
    }
    if (!(span>1e-7)) throw Error(Problem::Mesh);
    m.deflection=std::clamp(span*.001,.0001,10.);
    BRepMesh_IncrementalMesh mesher(shape,m.deflection,false,.25,false);
    if (!mesher.IsDone()) throw Error(Problem::Mesh);
    for (TopExp_Explorer it(shape,TopAbs_FACE);it.More();it.Next()) {
        auto face=TopoDS::Face(it.Current());
        TopLoc_Location loc;
        auto mesh=BRep_Tool::Triangulation(face,loc);
        if (mesh.IsNull() || !mesh->NbTriangles()) throw Error(Problem::Mesh);
        TDF_Label sub;
        int rgb=tool->FindSubShape(definition,face,sub)?color(sub):-1;
        nodes+=mesh->NbNodes();
        triangles+=mesh->NbTriangles();
        if (nodes>static3d::maxPoints || triangles>static3d::maxTriangles) throw Error(Problem::Limit);
        unsigned base=unsigned(data.vertices.size());
        if (base+size_t(mesh->NbNodes())>static3d::maxPoints ||
            data.triangles.size()+mesh->NbTriangles()>static3d::maxTriangles) throw Error(Problem::Limit);
        const auto& tr=loc.Transformation();
        bool flip=(face.Orientation()==TopAbs_REVERSED)!=bool(tr.IsNegative());
        for (int i=1;i<=mesh->NbNodes();++i) {
            auto p=mesh->Node(i).Transformed(tr);
            data.add({{p.X(),p.Y(),p.Z()}},0);
        }
        size_t before=data.triangles.size();
        for (int i=1;i<=mesh->NbTriangles();++i) {
            int a,b,c;
            mesh->Triangle(i).Get(a,b,c);
            if (std::min({a,b,c})<1 || std::max({a,b,c})>mesh->NbNodes()) throw Error(Problem::Mesh);
            if (flip) std::swap(b,c);
            auto p=mesh->Node(a);
            if (gp_Vec(p,mesh->Node(b)).Crossed(gp_Vec(p,mesh->Node(c))).SquareMagnitude()<=1e-30) {
                ++m.degenerate;
                continue;
            }
            m.faceRGB.push_back(rgb);
            data.triangles.push_back({base+a-1,base+b-1,base+c-1});
        }
        if (data.triangles.size()==before) throw Error(Problem::Mesh);
    }
}
struct Assembly {
    Model& m;
    Handle(XCAFDoc_ShapeTool) tool;
    std::map<std::string,int> definitions;
    size_t vertices=0,triangles=0;

    void visit(TDF_Label label,const TopLoc_Location& parent,int depth,int inherited) {
        if (depth>32 || m.nodes.size()>=10000) throw Error(Problem::Limit);
        int id=int(m.nodes.size());
        m.nodes.emplace_back();
        TDF_Label def=label;
        TopLoc_Location loc=parent;
        if (tool->IsReference(label)) {
            if (!tool->GetReferredShape(label,def)) throw Error(Problem::Transfer);
            loc=parent*tool->GetLocation(label);
        }
        auto& node=m.nodes[id];
        node.depth=depth;
        node.definition=name(def,m.incomplete);
        node.label=name(label,m.incomplete);
        if (node.label.empty()) node.label=node.definition;
        if (node.label.empty()) node.label="#"+std::to_string(id+1);
        node.rgb=color(label);
        if (node.rgb<0) node.rgb=color(def);
        if (node.rgb<0) node.rgb=inherited;
        node.visible=XCAFDoc_ColorTool::IsVisible(label) && XCAFDoc_ColorTool::IsVisible(def);
        if (tool->IsAssembly(def)) {
            TDF_LabelSequence children;
            if (!tool->GetComponents(def,children,false) || !children.Length()) throw Error(Problem::Transfer);
            // Never retain a vector reference across a recursive append.
            int rgb=node.rgb;
            bool visible=node.visible;
            for (int k=1;k<=children.Length();++k) {
                int child=int(m.nodes.size());
                visit(children.Value(k),loc,depth+1,rgb);
                auto& group=m.nodes[id];
                for (int j=0;j<3;++j) {
                    double a=m.nodes[child].low[j],b=m.nodes[child].high[j];
                    group.low[j]=k==1?a:std::min(group.low[j],a);
                    group.high[j]=k==1?b:std::max(group.high[j],b);
                }
            }
            if (!visible) for (size_t i=id;i<m.nodes.size();++i) m.nodes[i].visible=false;
        } else {
            TCollection_AsciiString entry;
            TDF_Tool::Entry(def,entry);
            auto item=definitions.emplace(entry.ToCString(),int(m.parts.size()));
            node.part=item.first->second;
            auto shape=tool->GetShape(def);
            if (shape.IsNull()) throw Error(Problem::Transfer);
            if (item.second) {
                m.parts.emplace_back();
                triangulate(shape,m.parts.back(),def,tool,vertices,triangles);
            }
            auto& part=m.parts[node.part];
            ++m.instances;
            m.solids+=part.solids; m.shells+=part.shells;
            m.faces+=int(part.mesh.faces); m.degenerate+=part.degenerate;
            m.triangles+=int(part.mesh.triangles.size());
            if (m.faces>maxFaces || m.solids>maxFaces || m.shells>maxFaces ||
                m.triangles>int(static3d::maxTriangles)) throw Error(Problem::Limit);
            auto& tr=loc.Transformation();
            node.mirrored=tr.IsNegative();
            for (int i=0;i<3;++i) for (int j=0;j<4;++j) node.matrix[i][j]=tr.Value(i+1,j+1);
            Bnd_Box box;
            BRepBndLib::AddOptimal(shape.Moved(loc),box,false,false);
            if (box.IsVoid() || box.IsOpen()) throw Error(Problem::Mesh);
            box.Get(node.low[0],node.low[1],node.low[2],node.high[0],node.high[1],node.high[2]);
            for (int j=0;j<3;++j) if (!(std::abs(node.low[j])<=1e9 && std::abs(node.high[j])<=1e9))
                throw Error(Problem::Limit);
        }
        m.nodes[id].end=int(m.nodes.size());
    }
    void build() {
        TDF_LabelSequence roots;
        tool->GetFreeShapes(roots);
        if (!roots.Length()) throw Error(Problem::Transfer);
        for (int k=1;k<=roots.Length();++k) {
            int i=int(m.nodes.size());
            visit(roots.Value(k),{},0,-1);
            for (int j=0;j<3;++j) {
                double a=m.nodes[i].low[j],b=m.nodes[i].high[j];
                m.low[j]=k==1?a:std::min(m.low[j],a);
                m.high[j]=k==1?b:std::max(m.high[j],b);
            }
        }
    }
};
}
Model load(const std::string& file) {
    try {
        auto path=std::filesystem::u8path(file);
        auto ext=path.extension().u8string();
        for (auto& c:ext) c=char(std::tolower((unsigned char)c));
        if (!accepts(ext) || !std::filesystem::is_regular_file(path) || !std::filesystem::file_size(path))
            throw Error(Problem::Read);
        if (std::filesystem::file_size(path)>64*1024*1024) throw Error(Problem::Limit);
        Model m;
        Handle(TDocStd_Document) doc=new TDocStd_Document("BinXCAF");
        auto tool=XCAFDoc_DocumentTool::ShapeTool(doc->Main());
        read(file,ext==".step" || ext==".stp",m,doc);
        if (m.sourceUnit.empty() || m.sourceUnit.size()>24 ||
            !std::all_of(m.sourceUnit.begin(),m.sourceUnit.end(),[](unsigned char c){return c>=32 && c<=126;}))
            m.sourceUnit="?";
        Assembly{m,tool,{}}.build();
        return m;
    } catch (const Error&) {throw;}
      catch (const std::bad_alloc&) {throw Error(Problem::Limit);}
      catch (const Standard_Failure&) {throw Error(Problem::Transfer);}
      catch (const std::exception&) {throw Error(Problem::Read);}
}
}
