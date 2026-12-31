// Standalone fixture generator. Run only in an empty staging directory.
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRep_Builder.hxx>
#include <STEPControl_Writer.hxx>
#include <StepData_StepModel.hxx>
#include <IGESControl_Writer.hxx>
#include <Interface_Static.hxx>
#include <IGESControl_Controller.hxx>
int main() {
    auto box=BRepPrimAPI_MakeBox(gp_Pnt(5,10,15),50.8,25.4,12.7).Shape();
    BRep_Builder builder;
    TopoDS_Compound parts;
    builder.MakeCompound(parts);
    builder.Add(parts,box);
    auto pin=BRepPrimAPI_MakeCylinder(6,20).Shape();
    gp_Trsf shift;
    shift.SetTranslation(gp_Vec(30,22,27.7));
    builder.Add(parts,pin.Moved(TopLoc_Location(shift)));
    STEPControl_Writer step;
    if (step.Transfer(parts,STEPControl_AsIs)!=IFSelect_RetDone ||
        step.Write("fixture.step")!=IFSelect_RetDone) return 1;
    IGESControl_Controller::Init();
    IGESControl_Writer iges("IN",1);
    if (!iges.AddShape(box) || !iges.Write("inch.igs")) return 2;
    if (!Interface_Static::SetCVal("write.step.unit","INCH")) return 3;
    STEPControl_Writer inch;
    inch.Model()->SetWriteLengthUnit(25.4);
    if (inch.Transfer(box,STEPControl_AsIs)!=IFSelect_RetDone ||
        inch.Write("inch.stp")!=IFSelect_RetDone) return 3;
}
