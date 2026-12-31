#pragma once
#include "data.h"
#include <charconv>
#include <string_view>

namespace static3d {
struct Reader {
    std::istream& in;
    int line=0;
    size_t bytes=0;
    char buf[8194];
    std::vector<std::string_view> words;
    explicit Reader(std::istream& stream):in(stream){}
    [[noreturn]] void fail(Problem p=Problem::Data) const {throw Error(p,line);}
    bool next() {
        words.clear();
        while (in.getline(buf,sizeof buf)) {
            auto n=in.gcount()-(in.eof()?0:1);
            bytes+=in.gcount();
            ++line;
            if (bytes>128*1024*1024) fail(Problem::Limit);
            std::string_view s(buf,n);
            if (line==1 && s.substr(0,3)=="\xef\xbb\xbf") s.remove_prefix(3);
            if (s.find('\0')!=s.npos) fail();
            s=s.substr(0,s.find('#'));
            while (!s.empty()) {
                auto start=s.find_first_not_of(" \t\r");
                if (start==s.npos) break;
                s.remove_prefix(start);
                auto end=s.find_first_of(" \t\r");
                words.push_back(s.substr(0,end));
                if (end==s.npos) break;
                s.remove_prefix(end);
            }
            if (!words.empty()) return true;
        }
        ++line;
        if (!in.eof() || in.bad()) fail(Problem::Limit);
        return false;
    }
    void require() {if (!next()) fail();}
    template<class T> T number(size_t i,Problem why=Problem::Data) const {
        if (i>=words.size()) fail(why);
        auto s=words[i];
        if (s.front()=='+') {
            s.remove_prefix(1);
            if (s.empty() || s.front()=='-') fail(why);
        }
        T v{};
        auto end=s.data()+s.size();
        auto res=std::from_chars(s.data(),end,v);
        if (res.ec!=std::errc{} || res.ptr!=end || !std::isfinite(v)) fail(why);
        return v;
    }
    Vertex vertex(bool normalized=false) const {
        Vertex v{{number<double>(0),number<double>(1),number<double>(2)}};
        for (size_t i=3;i<words.size();++i) {
            double c=normalized?number<double>(i,Problem::Color)*255:number<unsigned>(i,Problem::Color);
            if (c<0 || c>255 || i>6) fail(Problem::Color);
            v.color[i-3]=static_cast<unsigned char>(std::round(c));
        }
        return v;
    }
};
}
