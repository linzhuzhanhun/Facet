#include "inspect.h"
#include <iostream>
using namespace web3d;
void expect(bool ok) {if(!ok) throw std::runtime_error("Web3D mismatch");}
void reject(std::string s,bool xml=false) {
    try {parse(xml?s:"#VRML V2.0 utf8\n"+s,xml);} catch(const Error&) {return;}
    expect(false);
}
int main(int argc,char** argv) {
    expect(argc==3);
    auto base=std::string(argv[1])+"/panels.";
    auto winding=[](const Model& m) {
        expect(m.normals);
        for(auto t:m.mesh.triangles) {
            auto p=m.mesh.vertices[t[0]].p,b=m.mesh.vertices[t[1]].p,c=m.mesh.vertices[t[2]].p;
            for(int i=0;i<3;++i) {b[i]-=p[i];c[i]-=p[i];}
            for(auto id:t) {
                auto n=m.corners[id].normal;
                double dot=0,len=0;
                for(int i=0;i<3;++i) {
                    int j=(i+1)%3,k=(i+2)%3;
                    dot+=n[i]*(b[j]*c[k]-b[k]*c[j]);
                    len+=n[i]*n[i];
                }
                expect(dot>0 && std::abs(len-1)<1e-10);
            }
        }
    };
    auto verify=[&](const Model& m) {
        winding(m);
        expect(m.shapes==2 && m.mesh.triangles.size()==106);
        expect(m.mesh.low[0]==-1 && m.mesh.high[0]==7 && m.mesh.high[1]==3);
    };
    auto geometry=[](std::string node) {
        return parse("#VRML V2.0 utf8\nShape { geometry "+node+" }",false);
    };
    auto boxUV=[&](const Model& m,int mirror) {
        winding(m);
        expect(m.uvs && m.corners.size()==24);
        for(size_t i=0;i<24;++i) {
            auto c=m.corners[i];
            auto p=m.mesh.vertices[i].p,n=c.normal;
            p[0]*=mirror;
            n[0]*=mirror;
            expect(c.hasUV);
            double u=2*c.uv[0]-1,v=2*c.uv[1]-1;
            if(n[0]) expect(p[2]==-3*n[0]*u && p[1]==2*v);
            if(n[1]) expect(p[0]==u && p[2]==-3*n[1]*v);
            if(n[2]) expect(p[0]==n[2]*u && p[1]==2*v);
        }
    };
    boxUV(geometry("Box { size 2 4 6 }"),1);
    auto cap=[](const Model& m,size_t i,double radius) {
        auto& c=m.corners[i];
        auto p=m.mesh.vertices[i].p;
        expect(c.hasUV && std::abs(c.normal[1])==1);
        expect(std::abs(2*c.uv[0]-1-p[0]/radius)<1e-10);
        expect(std::abs(2*c.uv[1]-1+c.normal[1]*p[2]/radius)<1e-10);
    };
    auto cyl=geometry("Cylinder {}");
    auto checkInstances=[](const Model& scene,bool mirrored) {
        auto& parts=scene.instances;
        expect(parts.size()==3 && parts[1].mirrored==mirrored);
        expect(parts[0].name=="Plate" && parts[1].name=="Plate" && parts[1].occurrence==2);
        expect(parts[0].vertices==3 && parts[1].first==1 && parts[1].end==2);
        expect(parts[1].low[0]==-.6 && parts[1].high[0]==.6);
        expect(parts[2].generated && parts[2].vertices==482 && parts[2].end==962);
        Inspection s(scene);
        auto shoot=[&](double near=0.) {
            auto p=s.world({0,0,0});
            s.pick(scene,{p[0],p[1],2},{0,0,-1},near,10);
        };
        shoot();
        expect(s.selected==1 && s.triangle==1);
        s.pickUV(scene,{.5,.3});
        expect(s.triangle==1 && !s.ambiguous);
        s.pickUV(scene,{.99,.99});
        expect(s.triangle==-1 && s.selected==1);
        shoot(1.95);
        expect(s.selected==0);
        s.toggle(1);
        shoot();
        expect(s.selected==0 && s.triangle==0);
        s.isolate();
        expect(!s.visible(2) && s.visible(0));
        s.isolate();
        expect(s.visible(2) && !s.visible(1));
        s.toggle(0);
        shoot();
        expect(s.selected==-1);
        s.restore();
        shoot();
        expect(s.selected==1);
        s.pick(scene,{4,0,2},{0,0,-1},0,10);
        expect(s.selected==-1 && s.triangle==-1);
    };
    auto instancePath=std::string(argv[1])+"/instances.";
    checkInstances(load(instancePath+"wrl",false),false);
    auto box=geometry("Box {}");
    Inspection selection(box);
    selection.select(0);
    selection.pickUV(box,{.2,.35});
    expect(selection.ambiguous && selection.triangle==-1);
    expect(cyl.uvs && cyl.corners.size()==192);
    for(size_t i=0;i<192;++i) {
        auto c=cyl.corners[i];
        expect(c.hasUV);
        if(i>=128) {cap(cyl,i,1);continue;}
        auto p=cyl.mesh.vertices[i].p;
        double a=2*3.141592653589793*c.uv[0];
        expect(std::abs(p[0]+std::sin(a))<1e-10 && std::abs(p[2]+std::cos(a))<1e-10);
        expect(c.uv[1]==(p[1]+1)/2);
        if(i%4==0) expect(c.uv[0]-cyl.corners[i+3].uv[0]==1./32);
    }
    expect(cyl.mesh.vertices[95].p==cyl.mesh.vertices[96].p);
    expect(cyl.corners[95].uv[0]==0 && cyl.corners[96].uv[0]==1);
    auto disks=geometry("Cylinder { side FALSE radius 2 }");
    for(size_t i=0;i<64;++i) cap(disks,i,2);
    auto sphere=geometry("Sphere { radius 3 }");
    winding(sphere);
    expect(sphere.mesh.triangles.size()==960 && sphere.mesh.low[1]==-3 && sphere.mesh.high[0]==3);
    for(size_t i=0;i<sphere.corners.size();++i)
        for(int k=0;k<3;++k)
            expect(std::abs(sphere.mesh.vertices[i].p[k]-3*sphere.corners[i].normal[k])<1e-10);
    auto cone=geometry("Cone { bottomRadius 2 height 6 }");
    winding(cone);
    expect(cone.mesh.triangles.size()==62 && cone.mesh.low[0]==-2 && cone.mesh.high[1]==3);
    expect(std::abs(cone.corners[0].normal[1]-1/std::sqrt(10.))<1e-10);
    expect(cone.corners.back().normal[1]==-1);
    expect(geometry("Cone { bottom FALSE }").mesh.triangles.size()==32);
    expect(geometry("Cone { side FALSE }").mesh.high[1]==-1);
    for(auto bad:{"Sphere { radius 0 }","Cone { height -1 }","Cone { bottomRadius 0 }"}) {
        try {geometry(bad);expect(false);} catch(const Error& e) {expect(e.issue==Issue::Dimension);}
    }
    reject("Shape { geometry Cone { side FALSE bottom FALSE } }");
    // A triangle at a singularity uses the sector midpoint, never a
    // longitude from the other side of the rear seam.
    auto surface=[](const Model& m,bool ball) {
        int singular=0,seam0=0,seam1=0;
        for(auto t:m.mesh.triangles) {
            double lo=1,hi=0,mid=-1;
            for(auto i:t) {
                auto& c=m.corners[i];
                double u=c.uv[0],v=c.uv[1];
                expect(c.hasUV && u>=0 && u<=1 && v>=0 && v<=1);
                lo=std::min(lo,u);
                hi=std::max(hi,u);
                auto p=m.mesh.vertices[i].p;
                if(ball) expect(std::abs(p[1]-3*std::sin((v-.5)*3.141592653589793))<1e-9);
                else expect(p[1]==6*v-3);
                double r=std::hypot(p[0],p[2]);
                if(r<1e-10) {mid=u; ++singular;continue;}
                double angle=u*6.283185307179586;
                expect(std::abs(p[0]/r+std::sin(angle))<1e-9);
                expect(std::abs(p[2]/r+std::cos(angle))<1e-9);
                seam0+=u==0;
                seam1+=u==1;
            }
            expect(hi-lo==1./32);
            if(mid>=0) expect(mid==(lo+hi)/2);
        }
        expect(singular==(ball?64:32) && seam0 && seam1);
    };
    surface(sphere,true);
    surface(geometry("Cone { bottomRadius 2 height 6 bottom FALSE }"),false);
    for(size_t i=96;i<128;++i) cap(cone,i,2);
    auto roundBase=std::string(argv[1])+"/round.";
    auto roundScene=load(roundBase+"wrl",false);
    winding(roundScene);
    expect(roundScene.shapes==3 && roundScene.mesh.triangles.size()==1146);
    auto sameUV=[&](const Model& a,const Model& b) {
        winding(b);
        expect(a.corners.size()==b.corners.size());
        for(size_t i=0;i<a.corners.size();++i)
            expect(a.corners[i].hasUV && b.corners[i].hasUV && a.corners[i].uv==b.corners[i].uv);
    };
    auto prim=std::string(argv[1])+"/primitives.";
    auto w=load(prim+"wrl",false);
    verify(w);
    expect(w.mesh.low[2]==-3 && w.corners[0].color[1]==0 && w.corners.back().normal[1]==-1);
    std::string vr="#VRML V2.0 utf8\nShape { geometry Cylinder { ";
    expect(parse(vr+"}}",false).mesh.triangles.size()==124);
    auto lid=parse(vr+"side FALSE bottom FALSE }}",false);
    expect(lid.mesh.triangles.size()==30 && lid.mesh.low[1]==1);
    expect(parse(vr+"top FALSE bottom FALSE }}",false).mesh.triangles.size()==64);
    reject("Shape {geometry Box { size 2 -1 2 }}");
    reject("Shape {geometry Cylinder { radius 0 }}");
    reject("Shape {geometry Cylinder { height -1 }}");
    reject("Shape {geometry Cylinder { side FALSE top FALSE bottom FALSE }}");
    reject("Shape {geometry Box {} geometry Cylinder {}}");
    auto a=load(base+"wrl",false);
    expect(a.instances[0].colors && a.instances[0].perVertex && a.instances[0].normals && a.instances[0].vertices==5);
    expect(a.shapes==2 && a.reuses==1 && a.mesh.triangles.size()==6);
    expect(a.mesh.high[0]==4 && a.mesh.vertices[6].p[1]==1);
    expect(a.corners[3].uv[0]==.5 && a.corners[2].color[2]==255);
    expect(std::abs(a.corners[6].normal[1]-2/std::sqrt(5.))<1e-8);
    std::string shape="Shape {geometry IndexedFaceSet { coord Coordinate {point [0 0 0,1 0 0,1 1 0,0 1 0]} ";
    auto centered=parse("#VRML V2.0 utf8\nTransform { center 1 0 0 scaleOrientation 0 0 1 1.5707963267948966 scale 3 1 1 children [Transform { translation 2 1 0 children "+shape+"coordIndex [0 1 2] ccw FALSE }} }]}",false);
    expect(std::abs(centered.mesh.low[1]-3)<1e-10 && centered.mesh.triangles[0][0]==2);
    auto b=parse("#VRML V2.0 utf8\n"+shape+"coordIndex [0 1 2 -1 0 2 3] colorPerVertex FALSE color Color {color [1 0 0,0 1 0]} colorIndex [1 0] }}",false);
    expect(b.corners[0].color[1]==255 && b.corners[3].color[0]==255);
    reject(shape+"coordIndex [0 1 4] }}");
    reject(shape+"coordIndex [0 2 3 1] }}");
    reject(shape+"coordIndex [0 1 2] color Color { color [1 0 0] } }}");
    reject("DEF G Group {children [USE G]}");
    reject("Inline {url [\"file:///etc/passwd\"]}");
    reject("Script {}");
    reject(shape+"coordIndex [0 1 2]");
    std::string many="DEF One "+shape+"coordIndex [0 1 2] }}\n";
    for(int i=0;i<4096;++i) many+="USE One\n";
    reject(many);
    reject("Group { children [USE Forward DEF Forward Group {}] }");
    reject(shape+"coordIndex [0 1 2] texCoord TextureCoordinate {point [0 0 1 0 0 1]} texCoordIndex [0 1 3] }}");
    std::string deep;
    for(int i=0;i<70;++i) deep+="Group {children ";
    reject(deep+shape+"coordIndex [0 1 2] }}"+std::string(70,'}'));
    if(std::string(argv[2])=="TRUE" || std::string(argv[2])=="1") {
        boxUV(parse("<X3D><Scene><Transform scale='-1 1 1'><Shape><Box size='2 4 6'/></Shape></Transform></Scene></X3D>",true),-1);
        sameUV(roundScene,load(roundBase+"x3d",true));
        auto mirrored=parse("<X3D><Scene><Transform scale='-2 3 1' rotation='0 1 0 0.75'>"
            "<Shape><Cylinder/></Shape><Shape><Sphere/></Shape><Shape><Cone/></Shape>"
            "</Transform></Scene></X3D>",true);
        sameUV(roundScene,mirrored);
        reject("<X3D><Scene><Shape><Cone bottomRadius='-1'/></Shape></Scene></X3D>",true);
        auto both=parse("<X3D><Scene><Shape><Sphere/></Shape><Shape><Cone bottom='false'/></Shape></Scene></X3D>",true);
        winding(both);
        expect(both.mesh.triangles.size()==992 && both.mesh.high[1]==1);
        auto x=load(prim+"x3d",true);
        verify(x);
        expect(x.corners.back().normal[1]==1);
        reject("<X3D><Scene><Shape><Box size='1 0 1'/></Shape></Scene></X3D>",true);
        auto c=load(base+"x3d",true);
        checkInstances(load(instancePath+"x3d",true),true);
        expect(c.mesh.triangles==a.mesh.triangles);
        for(size_t i=0;i<a.corners.size();++i) {
            expect(c.mesh.vertices[i].p==a.mesh.vertices[i].p && c.corners[i].uv==a.corners[i].uv);
            expect(c.corners[i].normal==a.corners[i].normal && c.corners[i].color==a.corners[i].color);
        }
        auto with=[&](std::string item){
            std::string src="<X3D><Scene>"+item+"<Shape><IndexedFaceSet coordIndex='0 1 2'><Coordinate point='0 0 0 1 0 0 0 1 0'/></IndexedFaceSet></Shape></Scene></X3D>";
            reject(src,true);
        };
        with("<Group DEF='A&amp;B'/>");
        with("<Inline url='file:///tmp/other.x3d'/>");
        with("<Script/>");
        with("<Group DEF='loop'><Group USE='loop'/></Group>");
        with("<Shape USE='Missing'/>");
        auto unit=parse("<X3D><head><unit category='length' name='mm' conversionFactor='0.001'/></head><Scene><Shape><Appearance><Material diffuseColor='1 0 0'/></Appearance><IndexedFaceSet coordIndex='0 1 2'><Coordinate point='0 0 0 1 0 0 0 1 0'/></IndexedFaceSet></Shape></Scene></X3D>",true);
        auto rotated=parse("<X3D><head><unit category='angle' name='degree' conversionFactor='0.017453292519943295'/></head><Scene><Transform center='1 0 0' rotation='0 0 1 90'><Shape><IndexedFaceSet coordIndex='0 1 2'><Coordinate point='0 0 0 1 0 0 0 1 0'/></IndexedFaceSet></Shape></Transform></Scene></X3D>",true);
        expect(std::abs(rotated.mesh.vertices[0].p[0]-1)<1e-10 && std::abs(rotated.mesh.vertices[0].p[1]+1)<1e-10);
        expect(unit.meters==.001 && unit.corners[0].color[1]==0);
        reject("<!DOCTYPE X3D SYSTEM 'a'><X3D/>",true);
        reject("<X3D><Scene><Script/></Scene></X3D>",true);
        reject("<X3D><Scene><Inline url='https://example.invalid'/></Scene></X3D>",true);
        reject("<X3D><Scene><Group DEF='loop'><Group USE='loop'/></Group></Scene></X3D>",true);
        std::cout<<"X3D OK\n";
    } else {
        try {load(base+"x3d",true);expect(false);} catch(const Error& e) {expect(e.issue==Issue::XmlDisabled);}
    }
    std::cout<<"VRML OK\n";
}
