#include "core.h"
#include <iostream>
using namespace placement;
#define CHECK(c) do{if(!(c)) throw std::runtime_error(#c);}while(0)
void near(double a,double b) {CHECK(std::abs(a-b)<1e-8);}
void closeMatrix(Mat a,Mat b) {
    for(int i=0;i<3;i++) for(int j=0;j<3;j++) near(a[i][j],b[i][j]);
}
int main() {
    Point center{100,200,300};
    Pose p{{10,-20,30},{0,0,90},{2,3,4}};
    Map m(p,center);
    CHECK(m.relative(center)==p.position);
    auto q=m.relative({101,202,303});
    near(q[0],4);near(q[1],-18);near(q[2],42);
    for(double y:{-90.,-45.,0.,83.,90.,135.}) {
        Vec old{35,y,-60};
        closeMatrix(xyz(old),xyz(angles(xyz(old))));
        for(int i=0;i<3;++i) closeMatrix(xyz(worldTurn(old,axis(i),45)),compose(rotation(axis(i),45),xyz(old)));
    }
    double v;
    CHECK(parse("-.25",v) && v==-.25);
    for(auto invalid:{"","1..2","2-","nan","1e6","-","1.2.3"}) CHECK(!parse(invalid,v));
    CHECK(valid(p,100));p.scale[1]=0;CHECK(!valid(p,100));
    History h;
    for(int i=1;i<=40;++i) {Pose a;a.position[1]=i;h.commit(a);}
    CHECK(h.undo.size()==32);h.back();near(h.current.position[1],39);
    std::cout<<"pivot, local scale, world rotation, Euler singularities, numeric bounds and undo passed\n";
}
