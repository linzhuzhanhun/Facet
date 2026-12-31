#include "pick.h"
#include "uvcheck.h"
#include "density.h"
#include <fstream>
#include <iostream>
void require(bool ok) {if(!ok) throw std::runtime_error("USD test failed");}
void reject(const char* file,usd::Issue expected) {
    try {usd::load(file);} catch(const usd::Error& e) {require(e.issue==expected);return;}
    require(false);
}
int main() {
    {
        using namespace usd::uvcheck;
        usd::Session s("density.usdz");
        auto m=s.sample(0);
        auto& r=m->ranges[0];
        auto link=s.links[1];
        Tri uv;
        for(int k=0;k<3;++k) {
            auto p=r.alternate[m->mesh.triangles[2][k]-r.firstCorner];
            uv[k]={p[0],p[1]};
        }
        auto a=area(*m,2,uv);
        require(a.world==2 && a.raw==1 && m->meters==.5);
        Distribution stats;
        stats.add(2,a);stats.add(3,{2,2});stats.add(4,{0,2});stats.add(5,{2,0});
        require(stats.sum.ratio()==.75 && stats.least==2 && stats.most==3 && stats.excluded==2);
#ifdef FACET_TEST_IMAGES
        auto& img=s.images[link.image];
        require(img.width==8 && img.height==4);
        require(std::abs(density(a,m->meters,link,img)-std::sqrt(128.))<1e-8);
        require(!density(a,0,link,img) && !density(a,1,link,{}));
        link.matrix={};
        require(!density(a,1,link,img));
#endif
    }
    for(std::string file:{"split.usdz","stack.usdz","pair.usdz"}) {
        using namespace usd::uvcheck;
        usd::Session s(file);
        auto m=s.sample(0);
        auto get=[&](int i) {
            Tri t;
            for(int k=0;k<3;++k) {
                auto st=m->corners[m->mesh.triangles[i][k]].st;
                t[k]={st[0],st[1]};
            }
            return t;
        };
        auto all=[](int){return true;};
        Report r;
        r.run(0,4,all,get);
        int hits=0;
        for(int i=0;i<4;++i) hits+=contains(get(i),{.8,.35});
        if(file=="stack.usdz") {
            require(hits==2 && r.overlap==4 && !r.incomplete);
            r.run(0,4,[](int i){return i<2;},get);
            require(!r.overlap);
            r.run(0,4,all,get,0);
            require(r.incomplete);
        } else if(file=="split.usdz") {
            require(hits==1 && !r.overlap && !r.flat && !r.outside);
            usd::Pick p;
            p.part=0;p.triangle=3;p.bind(s,*m);
            require(p.link==1 && p.triangles==2 && p.faces==1);
        } else require(r.flat==2 && r.outside==2 && !r.overlap);
    }
    {
        usd::Session s("pick.usdz");
        usd::Pick p;
        usd::Framing frame({-.5,-.5,-.5},{.5,.5,.5});
        auto ray=[&](double time,double x,double nearT=0) {
            auto m=s.sample(time);
            p.trace(s,*m,frame,{x,.7,2},{0,0,-1},nearT,10);
        };
        ray(0,.4);
        require(p.link==3 && p.rows==3 && p.faces==1 && p.triangles==2);
        require(s.links[p.link].mesh=="/Copy1/Panel");
        ray(0,.4,1.99995);
        require(p.link==0);
        ray(1,.4);
        require(p.link==0);
        ray(1,3.4);
        require(p.link==3);
        ray(1,-2);
        require(p.part==-1 && p.link==-1 && !p.rows);
    }
    {
        usd::Session pair("pair.usdz");
        require(pair.links.size()==2);
        auto& left=pair.links[0];
        auto& right=pair.links[1];
        require(left.mesh=="/Pair" && left.slot==0 && left.s==0 && left.t==1);
        require(right.mesh=="/Pair" && right.slot==1 && right.s==2 && right.t==3);
        auto frame=pair.sample(0);
        auto& r=frame->ranges.at(0);
        usd::Pick pick;
        for(int side:{0,1}) {
            pick.trace(pair,*frame,{frame->mesh.low,frame->mesh.high},{side?.25:-.25,.05,2},{0,0,-1},0,10);
            require(pick.link==side && pick.faces==1 && pick.triangles==2);
            require(r.faces[pick.triangle]==unsigned(side) && pick.includes(*frame,2*side));
        }
        require(r.first==0 && r.end==4 && r.groups.size()==4 && r.alternate.size()==8);
        require(r.group(0)==left.group && r.group(1)==left.group && left.group!=right.group);
        require(r.group(2)==right.group && r.group(3)==right.group);
        for(unsigned k=0;k<4;++k) {
            auto uv=right.transform(r.alternate[4+k]);
            auto orig=frame->corners[k].st;
            require(std::abs(uv[0]-orig[0])<1e-6 && std::abs(uv[1]-orig[1])<1e-6);
            require(frame->corners[k+4].st[0]==0 && frame->corners[k+4].st[1]==0);
        }
    }
    {
        usd::Session uncovered("unbound.usdz");
        require(uncovered.links[0].reason==4 && uncovered.links[0].image==127);
        auto frame=uncovered.sample(0);
        require(frame->ranges.at(0).group(2)==0 && frame->ranges.at(0).group(0)!=0);
    }
    require(usd::Session("ambiguous.usdz").links.at(1).reason==2);
    require(usd::Session("dynamic.usdz").links.at(1).reason==1);
    require(usd::Session("indirect.usdz").links.at(1).reason==1);
    for(auto name:{"gap.usdz","overlap.usdz","badindex.usdz"}) reject(name,usd::Issue::Subset);
    {
        usd::Session maps("channels.usdz");
        require(maps.images.size()==2 && maps.links.size()==12);
        require(maps.links[0].mesh=="/Base/Panel" && maps.links[0].image==0 && maps.links[0].channel==0);
        require(maps.links[1].image==1 && maps.links[1].channel==2);
        require(maps.links[2].image==0 && maps.links[2].channel==4);
        auto m=maps.sample(0);
        require(m->ranges.size()==3 && m->paths[m->ranges[0].path]==maps.links[0].mesh);
#ifdef FACET_TEST_IMAGES
        auto& png=maps.images[0];
        auto& jpg=maps.images[1];
        require(png.width==2 && png.height==2 && png.alpha);
        require(png.rgba==std::vector<unsigned char>({240,20,40,0,10,220,30,64,20,60,230,128,240,180,20,255}));
        require(png.channel(0)[0]==240 && png.channel(0)[3]==255);
        for(unsigned c=1;c<=4;++c) {
            auto pixels=png.channel(c);
            for(int i=0;i<16;i+=4) require(pixels[i]==png.rgba[i+c-1] && pixels[i]==pixels[i+1]
                                           && pixels[i]==pixels[i+2] && pixels[i+3]==255);
        }
        require(!jpg.alpha && jpg.width==8 && jpg.height==8 && jpg.channel(4).empty());
        require(std::abs(int(jpg.rgba[0])-40)<4 && std::abs(int(jpg.rgba[1])-100)<4 && std::abs(int(jpg.rgba[2])-180)<4);
#else
        require(maps.images[0].rgba.empty());
#endif
    }
#ifdef FACET_TEST_IMAGES
    reject("corrupt.usdz",usd::Issue::ImageBad);
    reject("brokenjpg.usdz",usd::Issue::ImageBad);
    reject("sixteen.usdz",usd::Issue::ImageType);
    reject("large.usdz",usd::Issue::Limit);
    reject("total.usdz",usd::Issue::Limit);
#endif
    reject("wrongtype.usdz",usd::Issue::Package);
    {
        usd::Session package("paint.usdz");
        require(package.package.size()==7 && package.package[0].find("paint.usdc")==0);
        require(package.links[0].mesh=="/Base/Panel" && package.links[0].reason!=0);
        require(package.package[2].find("maps/idle.png")==0);
        require(package.package[3].find("/Base/Panel  diffuseColor <- maps/tile.png [rgb]")==0);
        for(size_t i=3;i<7;++i) require(package.package[i].find("idle.png")==std::string::npos);
        require(package.sample(0)->instances==3);
    }
    for(auto file:{"truncated.usdz","traversal.usdz","duplicate.usdz"})
        reject(file,usd::Issue::Package);
    reject("missing.usdz",usd::Issue::Missing);
    for(auto file:{"url.usdz","escape.usdz","external.usdz","inactive.usdz","metadata.usdz","paint.usdc"})
        reject(file,usd::Issue::External);
    {
        usd::Session anim("motion.usdz");
        require(anim.package.size()==1 && anim.animated && anim.rate==12);
        require(anim.keys==std::vector<double>({101,109,112,117,125}));
        require(anim.sample(105)->mesh.low[0]==1 && anim.sample(112)->empty());
        require(anim.sample(125)->mesh.triangles.size()==2);
        auto last=anim.sample(125);
        require(anim.hits==1 && anim.reads==3);
    }
    for(auto file:{"panel.usda","panel.usdc","panel.usd","panel.usdz","ascii.USDZ"}) {
        auto m=usd::load(file);
        require(m.up==2 && m.meters==.01 && m.instances==3 && m.hidden==1);
        require(m.meshes==3 && m.mesh.faces==3 && m.mesh.triangles.size()==6 && !m.cages);
        require(m.mesh.high==static3d::Vec{7,2,0} && m.mesh.low==static3d::Vec{0,0,0});
        require(m.corners[0].color[0]==255 && m.corners[1].st[0]==1 && m.corners[1].st[1]==0);
        require(std::abs(m.corners[4].normal[0]-2/std::sqrt(5.))<1e-6);
    }
    auto plain=usd::load("plain.usda");
    require(plain.up==0 && plain.meters==0 && plain.cages==1 && plain.skipped==1);
    require(plain.mesh.vertices.front().p[1]==1 && plain.mesh.low[0]==-1);
    reject("over.usdz",usd::Issue::Limit);
    reject("bad.usdc",usd::Issue::Invalid);
    reject("external.usda",usd::Issue::External);
    reject("deep.usda",usd::Issue::Limit);
    std::ofstream("asset.usda")<<"#usda 1.0\ndef Xform \"A\" {\n asset file = @https://example.invalid/map.png@\n}\n";
    reject("asset.usda",usd::Issue::External);
    std::ofstream("short.usdc")<<"PXR-USDC";
    reject("short.usdc",usd::Issue::Invalid);
    usd::Session s("motion.usdc");
    require(s.begin==101 && s.end==125 && s.rate==12 && s.animated);
    require(s.keys==std::vector<double>({101,109,112,117,125}));
    require(s.step(105,1)==109 && s.step(105,-1)==101 && s.step(125,1)==125);
    auto first=s.sample(101), between=s.sample(105);
    require(first->mesh.low[0]==0 && between->mesh.low[0]==1 && between->mesh.high[0]==3);
    require(between->mesh.triangles.size()==1 && between->corners.size()==3);
    require(s.sample(101)==first);
    require(s.sample(112)->hidden==1 && s.sample(116.5)->mesh.vertices.empty());
    auto last=s.sample(125);
    require(last->mesh.low[0]==6 && last->mesh.high[0]==10 && last->mesh.triangles.size()==2);
    require(s.sample(101)!=first);
    usd::Session bad("broken.usda");
    auto valid=bad.sample(101);
    try {bad.sample(109); require(false);} catch(const usd::Error& e) {require(e.issue==usd::Issue::Invalid);}
    require(valid->mesh.high[0]==1 && bad.sample(117)->mesh.triangles.size()==2);
    usd::Session depth("depth.usda");
    require(depth.begin==-3 && depth.end==7 && depth.sample(6)->meshes==2 && depth.sample(7)->meshes==1);
    usd::Session fx("effects.usdc");
    auto f=fx.sample(0);
    require(f->points.size()==3 && f->controls.size()==3 && f->strands.at(0).closed);
    require(f->mesh.low==static3d::Vec{1,1,0} && f->mesh.high==static3d::Vec{4,2,0});
    require(fx.sample(1)->points.size()==2 && fx.sample(2)->empty() && fx.sample(3)->points.size()==1);
    reject("cubic.usda",usd::Issue::Curve);
    std::cout<<"USD tests passed\n";
}
