// Anonymous input/output only. The optional worker is selected at build time.
#include "image.h"
#include <cerrno>
#include <chrono>
#include <fcntl.h>
#include <spawn.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
namespace raster {
namespace {

struct Memory {
    int fd=memfd_create("facet-raster",MFD_CLOEXEC|MFD_ALLOW_SEALING);
    ~Memory(){if(fd>=0) close(fd);}
};
struct Actions {
    posix_spawn_file_actions_t a;
    Actions(){if(posix_spawn_file_actions_init(&a)) throw Failure(Issue::Read);}
    ~Actions(){posix_spawn_file_actions_destroy(&a);}
};
Bytes run(const Bytes& b,size_t total,char** argv,char** env,Issue issue) {
    auto ensure=[issue](bool ok){if(!ok) throw Failure(issue);};
    Memory input,output;
    ensure(input.fd>2 && output.fd>2);
    ensure(write(input.fd,b.data(),b.size())==ssize_t(b.size()) && lseek(input.fd,0,SEEK_SET)==0);
    ensure(fcntl(input.fd,F_ADD_SEALS,F_SEAL_WRITE|F_SEAL_GROW|F_SEAL_SHRINK|F_SEAL_SEAL)==0);
    Actions actions;
    auto a=&actions.a;
    ensure(!posix_spawn_file_actions_adddup2(a,input.fd,0) &&
           !posix_spawn_file_actions_adddup2(a,output.fd,1) &&
           !posix_spawn_file_actions_addopen(a,2,"/dev/null",O_WRONLY,0) &&
           !posix_spawn_file_actions_addclosefrom_np(a,3));
    pid_t child;
    ensure(!posix_spawn(&child,argv[0],a,nullptr,argv,env));
    auto until=std::chrono::steady_clock::now()+std::chrono::seconds(6);
    int status=0;
    for(;;) {
        pid_t result=waitpid(child,&status,WNOHANG);
        if(result==child) break;
        ensure(result>=0 || errno==EINTR);
        if(std::chrono::steady_clock::now()>=until) {
            kill(child,SIGKILL);
            while(waitpid(child,&status,0)<0 && errno==EINTR) {}
            throw Failure(issue);
        }
        usleep(5000);
    }
    if(issue==Issue::Exr && WIFEXITED(status)) {
        switch(WEXITSTATUS(status)) {
            case 40: throw Failure(Issue::ExrWindow);
            case 41: throw Failure(Issue::ExrSampling);
            case 42: throw Failure(Issue::ExrChannels);
            case 43: throw Failure(Issue::ExrProfile);
        }
    }
    auto n=lseek(output.fd,0,SEEK_END);
    ensure(WIFEXITED(status) && !WEXITSTATUS(status) && n>0 && n<=off_t(total));
    Bytes decoded(n);
    ensure(pread(output.fd,decoded.data(),n,0)==n);
    return decoded;
}
}
#ifdef FACET_BASIS
Bytes runBasis(const Bytes& b,size_t total) {
    char path[]=FACET_BASIS_HELPER;
    char* argv[]={path,nullptr};
    char* env[]={nullptr};
    auto out=run(b,total,argv,env,Issue::BasisFailed);
    if(out.size()!=total) throw Failure(Issue::BasisFailed);
    return out;
}
#endif
#ifdef FACET_EXR
Bytes runExr(const Bytes& b) {
    char path[]=FACET_EXR_PYTHON,flag[]="-I",script[]=FACET_EXR_SCRIPT,modules[]=FACET_EXR_MODULES;
    char threads[]="OPENBLAS_NUM_THREADS=1",omp[]="OMP_NUM_THREADS=1";
    char* argv[]={path,flag,script,modules,nullptr};
    char* env[]={threads,omp,nullptr};
    return run(b,(64u<<20)+24,argv,env,Issue::Exr);
}
#endif
}
