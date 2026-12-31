#pragma once
#include "entry.h"
#include <csignal>
#include <chrono>

namespace thumb {
inline volatile std::sig_atomic_t interrupted=0;
inline void cancelBatch(int) {interrupted=1;}
inline int batch(int argc,char** argv) {
    bool alpha=false;
    Style style=Style::White;
    if(argc<4 || !options(argc,argv,style,alpha)) {
        std::cerr<<"Facet --thumbnails 输入目录 输出目录 [--material | --vertex] [--transparent]\n";
        return 2;
    }
    std::signal(SIGINT,cancelBatch);
    auto start=std::chrono::steady_clock::now();
    try {
        const auto in=fs::u8path(argv[2]),out=fs::u8path(argv[3]);
        if(!fs::is_directory(fs::symlink_status(in)) || !fs::is_directory(fs::symlink_status(out)) ||
           fs::equivalent(in,out)) {
            std::cerr<<"请选择两个不同的已有目录，不接受目录链接\n";
            return 2;
        }
        std::vector<fs::path> files;
        size_t entries=0;
        for(auto& entry:fs::directory_iterator(in)) {
            if(interrupted) return 130;
            if(++entries>16384) {std::cerr<<"目录项超过 16384，未开始输出\n";return 2;}
            if(!extension(entry.path(),".fbx") || !fs::is_regular_file(entry.symlink_status())) continue;
            if(files.size()==256) {std::cerr<<"FBX 超过 256 个，未开始输出\n";return 2;}
            files.push_back(entry.path());
        }
        if(files.empty()) {std::cerr<<"本层没有可处理的常规 FBX 文件\n";return 2;}
        std::sort(files.begin(),files.end());
        unsigned done=0,skipped=0,failed=0;
        for(auto& src:files) {
            PollInputEvents();
            if(interrupted || WindowShouldClose()) {interrupted=1;break;}
            auto dst=destination(out/src.filename(),style,alpha);
            std::cerr<<'['<<done+skipped+failed+1<<'/'<<files.size()<<"] "<<src.filename().u8string()<<"  ";
            try {
                if(fs::exists(fs::symlink_status(dst))) {
                    std::cerr<<"目标已存在，未核验，跳过 "<<dst.u8string()<<'\n';
                    ++skipped;continue;
                }
                if(!fs::is_regular_file(fs::symlink_status(src)) || fs::file_size(src)>(64u<<20))
                    throw std::length_error("FBX");
                auto result=generate(src,dst,style,alpha,true);
                if(result==Result::Ok) ++done;
                else if(result==Result::Exists) ++skipped;
                else ++failed;
            } catch(const std::length_error&) {++failed;std::cerr<<"超出批量资源上限或源不可用\n";}
              catch(const std::exception& e) {++failed;std::cerr<<"生成失败 "<<e.what()<<'\n';}
        }
        auto elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
        std::cerr<<(interrupted?"已取消":"处理结束")<<" 生成 "<<done<<" 跳过 "<<skipped<<" 失败 "<<failed
                 <<" 未处理 "<<files.size()-done-skipped-failed<<" 耗时 "<<elapsed<<" 秒\n";
        return interrupted?130:failed?1:skipped?3:0;
    } catch(const std::exception& e) {
        std::cerr<<"目录或路径错误 "<<e.what()<<'\n';
        return 2;
    }
}
}
