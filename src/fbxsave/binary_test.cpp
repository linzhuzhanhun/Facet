#include "static.h"
#include <iostream>
using namespace placement;
using namespace placement::fbxsave;
int main(int argc,char **argv) {
    if(argc!=2 && argc!=3) return 1;
    auto path=fs::u8path(argv[1]);
    auto read=[](fs::path file) {
        std::ifstream f(file,std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(f),{});
    };
    auto original=read(path);
    auto id=project::identify(path);
    Bounds box(loadFbx(argv[1]));
    Pose pose{{10,20,30},{0,0,90},{2,2,2}};
    if(argc==3) pose.scale={2,1,1};
    auto dst=save(path,id,box,pose);
    auto output=read(dst);
    require(read(path)==original && output.size()==original.size());
    auto copy=original;
    BinarySlots slots{copy};
    slots.validate();
    for(auto pos:slots.slots) {
        require(pos!=0);
        for(int i=0;i<3;i++) copy.replace(pos+9*i+1,8,output,pos+9*i+1,8);
    }
    require(copy==output);
    try {save(path,id,box,pose);return 2;} catch(Issue e){require(e==Issue::Exists);}
    require(read(dst)==output);
    auto reject=[&](std::string s) {
        try {transform(s,box,pose);} catch(Issue){return;}
        throw std::runtime_error("invalid binary accepted");
    };
    reject(original.substr(0,original.size()-1));
    for(size_t i:{size_t(23),size_t(30),slots.slots[0],original.size()-1}) {
        auto bad=original;bad[i]^=127;reject(bad);
    }
    if(slots.version==7500) {
        for(size_t i:{31u,39u,47u}) {
            auto bad=original;bad[i]=1;reject(bad);
        }
        auto bad=original;bad[bad.size()-140]^=1;reject(bad);
        auto header=original.find("FBXVersion");
        require(header!=original.npos && header+11<original.size());
        bad=original;bad[header+11]^=1;reject(bad);
        bad=original;bad[slots.slots[2]+8]^=0x80;reject(bad);
    }
    pose.scale[1]=.5;
    try {transform(original,box,pose);return 3;} catch(Issue e){require(e==Issue::Shear);}
    pose.scale[1]=0;reject(original);
    pose.scale[1]=-1;reject(original);
    std::cout<<"binary preservation and refusals passed\n";
}
