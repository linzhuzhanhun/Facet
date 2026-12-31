#include "maps.h"
#include "input.h"
#include "measure.h"
#include <iostream>
#define CHECK(x) if (!(x)) { std::cerr << #x << '\n'; return 1; }
int main() {
    Controls c;
    c.execute(Command::Orbit,{50,-20});
    CHECK(c.yaw<.62f && c.pitch<.32f)
    c.execute(Command::Pan,{24,15});
    CHECK(Vector3Length(c.target)>.01f)
    c.execute(Command::Zoom,{0,1});
    CHECK(c.radius<2.65f)
    c.execute(Command::Focus);
    CHECK(c.radius==2.65f && Vector3Length(c.target)==0)
    c.execute(Command::Human);
    c.execute(Command::Both);
    c.execute(Command::Wire);
    c.execute(Command::White);
    CHECK(c.human==Reference::Off && c.both && c.wire && c.white)
    c.execute(Command::Human);
    CHECK(c.human==Reference::Beside)
    c.execute(Command::Human);
    CHECK(c.human==Reference::World)
    c.calibrated=false;
    for(int i=0;i<3;i++) c.execute(Command::Human);
    CHECK(c.human==Reference::World)
    auto before=c.camera();
    c.execute(Command::Light,{1,0});
    CHECK(c.light>1 && Vector3Equals(before.position,c.camera().position))
    c.execute(Command::Channel,{4,0});
    CHECK(c.vertex && c.vertexChannel==4 && !c.white)
    c.execute(Command::Maps);
    c.execute(Command::Channel,{2,0});
    CHECK(c.texChannel==2 && c.vertexChannel==4)
    Color sample{11,22,33,44};
    for (int i=1;i<=4;++i) {
        auto gray=channel(sample,i);
        CHECK(gray.r==11*i && gray.g==gray.r && gray.b==gray.r && gray.a==255)
    }
    CHECK(maps::decode({"../outside.png"},".").state=="Outside folder")
    CHECK(maps::decode({"missing.png"},".").state=="Missing")
    CHECK(maps::decode({"//server/file.png"},".").state=="Blocked path")
    auto s=loadFbx("house.fbx");
    Bounds b(s);
    CHECK(b.height()==200 && b.reference(s)==.9 && s.vertices==10)
    auto z=loadFbx("z.fbx");
    CHECK(Bounds(z).reference(z)==0)
}
