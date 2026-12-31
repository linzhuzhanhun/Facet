#pragma once
#include "../new_file.h"
#include "core.h"
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <cstdio>
#include <cstdint>
#include <cerrno>

namespace placement::project {
namespace fs=std::filesystem;
using U=std::uint64_t;
// Accidental mismatch detection only. Project data never authorizes file access.
inline U digest(const char* data,size_t n,U h=14695981039346656037ull) {
    for(size_t i=0;i<n;++i) h=(h^static_cast<unsigned char>(data[i]))*1099511628211ull;
    return h;
}
struct Identity {
    U bytes=0,hash=0;
    bool operator==(Identity b) const {return bytes && bytes==b.bytes && hash==b.hash;}
};
inline Identity identify(const fs::path& path) noexcept {
    try {
        if(!fs::is_regular_file(fs::symlink_status(path))) return {};
        auto n=fs::file_size(path);
        if(!n || n>256ull*1024*1024) return {};
        std::ifstream in(path,std::ios::binary);
        char buffer[32768];
        U h=digest("",0);
        for(U left=n;left;) {
            auto k=std::min<U>(sizeof buffer,left);
            if(!in.read(buffer,k)) return {};
            h=digest(buffer,k,h);left-=k;
        }
        if(in.peek()==EOF && !in.bad()) return {n,h};
    } catch(...) {}
    return {};
}
enum class Error { Source, Invalid, Write };
inline std::string header(const fs::path& src,Identity id,double unit,const Bounds& b) {
    auto name=src.filename().u8string();
    auto c=b.center();
    if(!id.bytes || name.empty() || name.size()>512 || !std::isfinite(unit) || unit<0 ||
       !std::isfinite(c.x)||!std::isfinite(c.y)||!std::isfinite(c.z)) throw Error::Source;
    std::ostringstream o;o.imbue(std::locale::classic());
    o<<"Facet-Transform 1\nsource-utf8-hex "<<std::hex;
    for(unsigned char ch:name) o<<std::setw(2)<<std::setfill('0')<<unsigned(ch);
    o<<"\nfnv1a64 "<<id.hash<<std::dec<<" bytes "<<id.bytes<<std::setprecision(17)
     <<"\nmeters-per-unit "<<unit<<"\nY-up original-AABB-center "<<c.x<<' '<<c.y<<' '<<c.z
     <<"\nworld-offset XYZ-degrees local-scale\n";
    return o.str();
}
inline std::string encode(const std::string& prefix,const Pose& p,double span) {
    if(!valid(p,span)) throw Error::Invalid;
    std::ostringstream o;o.imbue(std::locale::classic());
    o<<prefix<<std::setprecision(17);
    for(auto v:{p.position,p.degrees,p.scale}) o<<v[0]<<' '<<v[1]<<' '<<v[2]<<'\n';
    auto body=o.str();
    return body+"check "+std::to_string(digest(body.data(),body.size()))+"\n";
}
inline Pose read(const fs::path& file,const std::string& prefix,double span) {
    if(!fs::is_regular_file(fs::symlink_status(file)) || fs::file_size(file)>4096) throw Error::Invalid;
    std::ifstream in(file,std::ios::binary);
    char data[4097];in.read(data,sizeof data);
    if(!in.eof() || in.bad() || in.gcount()>4096) throw Error::Invalid;
    std::string raw(data,in.gcount());
    if(raw.compare(0,prefix.size(),prefix)) throw Error::Invalid;
    std::istringstream values(raw.substr(prefix.size()));values.imbue(std::locale::classic());
    Pose p;
    for(auto v:{&p.position,&p.degrees,&p.scale}) for(double& x:*v)
        if(!(values>>x) || !std::isfinite(x)) throw Error::Invalid;
    if(raw!=encode(prefix,p,span)) throw Error::Invalid;
    return p;
}
inline fs::path save(fs::path src,const std::string& bytes) {
    for(int i=0;i<1000;++i) {
        auto dest=src;
        if(i) dest+="."+std::to_string(i);
        dest+=".facet";
        FILE* f=output::createNew(dest);
        if(!f) {if(errno==EEXIST) continue;throw Error::Write;}
        bool ok=std::fwrite(bytes.data(),1,bytes.size(),f)==bytes.size();
        if(std::fclose(f) || !ok) throw Error::Write;
        return dest;
    }
    throw Error::Write;
}
}
