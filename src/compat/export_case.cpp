#include "../fbxsave/static.h"
int main(int argc,char** argv) {
    if(argc!=2) return 1;
    auto s=loadFbx(argv[1]);
    auto src=std::filesystem::u8path(argv[1]);
    placement::fbxsave::save(src,placement::project::identify(src),Bounds(s),{{10,20,30},{0,0,90},{2,.5,1}});
}
