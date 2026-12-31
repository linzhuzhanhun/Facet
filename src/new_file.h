#pragma once
#include <cerrno>
#include <cstdio>
#include <filesystem>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>
#endif

namespace output {
// The legacy Windows CRT does not reliably support the C11 fopen 'x' suffix.
// Request exclusive creation on the original wide path, without a pre-check.
inline FILE* createNew(const std::filesystem::path& path){
#ifdef _WIN32
    int fd=_wopen(path.c_str(),_O_BINARY|_O_WRONLY|_O_CREAT|_O_EXCL|_O_NOINHERIT,
                  _S_IREAD|_S_IWRITE);
    if(fd<0)return nullptr;
    FILE* stream=_fdopen(fd,"wb");
    if(!stream){
        int error=errno;
        _close(fd);
        errno=error;
    }
    return stream;
#else
    return std::fopen(path.c_str(),"wbx");
#endif
}
}
