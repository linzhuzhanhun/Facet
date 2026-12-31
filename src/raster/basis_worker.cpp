// This executable is the only process linked to libktx. No path input.
#include <ktx.h>
#include <algorithm>
#include <cstdint>
#include <cstddef>
#include <vector>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace {
bool limit(int type,rlim_t n) {
    rlimit lim{n,n};
    return !setrlimit(type,&lim);
}
bool isolate() {
    if(!limit(RLIMIT_AS,384u<<20) || !limit(RLIMIT_CPU,4) || !limit(RLIMIT_CORE,0) ||
       !limit(RLIMIT_FSIZE,48u<<20) || !limit(RLIMIT_NOFILE,3)) return false;
    alarm(5);
#define ALLOW(name) BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,SYS_##name,0,1),BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ALLOW)
    sock_filter rules[]={
        BPF_STMT(BPF_LD|BPF_W|BPF_ABS,offsetof(seccomp_data,arch)),
        BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,AUDIT_ARCH_X86_64,1,0),
        BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_KILL_PROCESS),
        BPF_STMT(BPF_LD|BPF_W|BPF_ABS,offsetof(seccomp_data,nr)),
        ALLOW(read),ALLOW(write),ALLOW(close),ALLOW(brk),ALLOW(mmap),ALLOW(munmap),
        ALLOW(mremap),ALLOW(mprotect),ALLOW(madvise),ALLOW(futex),ALLOW(clock_gettime),
        ALLOW(rt_sigreturn),ALLOW(exit_group),ALLOW(exit),
        BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_KILL_PROCESS)
    };
#undef ALLOW
    sock_fprog prog{static_cast<unsigned short>(sizeof(rules)/sizeof(*rules)),rules};
    return !prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0) && !prctl(PR_SET_SECCOMP,SECCOMP_MODE_FILTER,&prog);
}
bool transcode(ktxTexture2* t) {
    if(!t || !ktxTexture2_NeedsTranscoding(t) || t->numDimensions!=2 || !t->baseWidth ||
       !t->baseHeight || t->baseWidth>8192 || t->baseHeight>8192 || !t->numLevels ||
       t->numLevels>14 || !t->numLayers || t->numLayers>2048 ||
       (t->numFaces!=1 && t->numFaces!=6)) return false;
    uint64_t total=0;
    for(unsigned i=0;i<t->numLevels;++i)
        total+=4ull*std::max(1u,t->baseWidth>>i)*std::max(1u,t->baseHeight>>i)*t->numLayers*t->numFaces;
    if(total>(48u<<20) || ktxTexture2_TranscodeBasis(t,KTX_TTF_RGBA32,0)!=KTX_SUCCESS ||
       !t->pData || (t->vkFormat!=37 && t->vkFormat!=43)) return false;
    for(unsigned i=0;i<t->numLevels;++i) {
        size_t n=4ull*std::max(1u,t->baseWidth>>i)*std::max(1u,t->baseHeight>>i);
        if(ktxTexture_GetImageSize(ktxTexture(t),i)!=n) return false;
        for(unsigned j=0;j<t->numLayers;++j) for(unsigned k=0;k<t->numFaces;++k) {
            ktx_size_t offset=0;
            if(ktxTexture2_GetImageOffset(t,i,j,k,&offset)!=KTX_SUCCESS ||
               offset>t->dataSize || n>t->dataSize-offset ||
               write(1,t->pData+offset,n)!=ssize_t(n)) return false;
        }
    }
    return true;
}
}
int main() {
    auto size=lseek(0,0,SEEK_END);
    if(size<104 || size>(32<<20) || lseek(0,0,SEEK_SET)!=0 || !isolate()) return 1;
    std::vector<uint8_t> input(size);
    if(read(0,input.data(),input.size())!=size) return 2;
    ktxTexture2* texture=nullptr;
    if(ktxTexture2_CreateFromMemory(input.data(),input.size(),KTX_TEXTURE_CREATE_LOAD_IMAGE_DATA_BIT|
            KTX_TEXTURE_CREATE_SKIP_KVDATA_BIT,&texture)!=KTX_SUCCESS) return 3;
    bool ok=transcode(texture);
    ktxTexture2_Destroy(texture);
    return ok?0:4;
}
