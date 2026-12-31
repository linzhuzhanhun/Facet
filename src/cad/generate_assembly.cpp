// Optional fixture exporter, run in an empty staging directory.
#include <BRepPrimAPI_MakeBox.hxx>
#include <STEPCAFControl_Writer.hxx>
#include <IGESCAFControl_Writer.hxx>
#include <TDocStd_Document.hxx>
#include <TDataStd_Name.hxx>
#include <XCAFDoc_DocumentTool.hxx>
#include <XCAFDoc_ColorTool.hxx>
#include <XCAFDoc_ShapeTool.hxx>
#include <TopExp_Explorer.hxx>
#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
int main() {
    Handle(TDocStd_Document) doc=new TDocStd_Document("BinXCAF");
    auto shapes=XCAFDoc_DocumentTool::ShapeTool(doc->Main());
    auto colors=XCAFDoc_DocumentTool::ColorTool(doc->Main());
    auto solid=BRepPrimAPI_MakeBox(30,12,8).Shape();
    auto part=shapes->AddShape(solid,false);
    TDataStd_Name::Set(part,"Rail");
    colors->SetColor(part,Quantity_Color(0.12,0.55,0.95,Quantity_TOC_sRGB),XCAFDoc_ColorSurf);
    for (TopExp_Explorer it(solid,TopAbs_FACE);it.More();it.Next()) {
        Bnd_Box box;
        BRepBndLib::AddOptimal(it.Current(),box,false,false);
        if (box.CornerMin().Z()>7.99)
            colors->SetColor(shapes->AddSubShape(part,it.Current()),
                Quantity_Color(1.,.25,.1,Quantity_TOC_sRGB),XCAFDoc_ColorSurf);
    }
    auto pair=shapes->NewShape();
    auto root=shapes->NewShape();
    auto add=[&](TDF_Label parent,TDF_Label def,const char* name,double x,double y,double z,bool rotate){
        gp_Trsf tr;
        if (rotate) tr.SetRotation(gp::OZ(),std::acos(-1.)/2);
        tr.SetTranslationPart(gp_Vec(x,y,z));
        auto occurrence=shapes->AddComponent(parent,def,TopLoc_Location(tr));
        TDataStd_Name::Set(occurrence,name);
    };
    add(pair,part,"Left",0,0,0,false);
    add(pair,part,"Right",48,0,0,true);
    add(root,pair,"Lower",5,3,0,false);
    add(root,pair,"Upper",5,3,20,false);
    shapes->UpdateAssemblies();
    TDataStd_Name::Set(pair,"Pair");
    TDataStd_Name::Set(root,"Rack");
    STEPCAFControl_Writer writer;
    writer.SetColorMode(true);
    writer.SetNameMode(true);
    if (!writer.Transfer(doc,STEPControl_AsIs) || writer.Write("rack.step")!=IFSelect_RetDone) return 1;
    IGESCAFControl_Writer iges;
    if (!iges.Transfer(doc) || !iges.Write("rack.iges")) return 2;
}
