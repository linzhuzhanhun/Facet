#include "model.h"
#include <cstdio>
#include <strings.h>
#include <memory>
#include <chrono>
#include <deque>
#include <cstring>
#include <poll.h>
#include <sys/socket.h>
#include <fcntl.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

namespace usd {
namespace {
void check(bool ok,Issue i=Issue::Invalid) {if(!ok) throw Error(i);}
using File=std::unique_ptr<FILE,int(*)(FILE*)>;
struct Actions {
    posix_spawn_file_actions_t value;
    Actions(){check(posix_spawn_file_actions_init(&value)==0,Issue::Guard);}
    ~Actions(){posix_spawn_file_actions_destroy(&value);}
};
struct Socket {
    int fd=-1;
    ~Socket(){if(fd>=0) close(fd);}
};
struct Process {
    Socket port;
    pid_t pid=-1;
    void stop() {
        if(pid<=0) return;
        shutdown(port.fd,SHUT_RDWR);
        kill(pid,SIGKILL);
        while(waitpid(pid,nullptr,0)<0 && errno==EINTR) {}
        pid=-1;
    }
    ~Process(){stop();}
    void start(const std::string& path,bool package) {
        int fd=open(path.c_str(),O_RDONLY|O_NONBLOCK|O_NOFOLLOW|O_CLOEXEC);
        check(fd>=0);
        File source(fdopen(fd,"rb"),fclose);
        if(!source) {close(fd);throw Error(Issue::Invalid);}
        struct stat info{};
        check(fstat(fd,&info)==0 && S_ISREG(info.st_mode));
        check(info.st_size<=(32<<20),Issue::Limit);
        int pair[2];
        check(socketpair(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0,pair)==0,Issue::Guard);
        port.fd=pair[0];
        Socket peer{pair[1]};
        Actions actions;
        auto a=&actions.value;
        check(!posix_spawn_file_actions_adddup2(a,fd,0) &&
              !posix_spawn_file_actions_adddup2(a,peer.fd,1) &&
              !posix_spawn_file_actions_addopen(a,2,"/dev/null",O_WRONLY,0) &&
              !posix_spawn_file_actions_addclosefrom_np(a,3),Issue::Guard);
        char python[]=FACET_USD_PYTHON, reader[]=FACET_USD_READER, isolate[]="-I",noWrite[]="-B";
        char threads[]="PXR_WORK_THREAD_LIMIT=1",search[]="PATH=/usr/bin:/bin";
        char usdz[]="usdz";
#ifdef FACET_USD_CODEC
        char library[]=FACET_USD_CODEC;
        char* codec=library;
#else
        char* codec=nullptr;
#endif
        char* args[]={python,isolate,noWrite,reader,package?usdz:nullptr,package?codec:nullptr,nullptr};
        char* env[]={threads,search,nullptr};
        pid_t child;
        check(posix_spawn(&child,python,a,nullptr,args,env)==0,Issue::Guard);
        pid=child;
    }
    using Clock=std::chrono::steady_clock;
    void receive(void* dest,size_t left,Clock::time_point deadline,Cancel cancel) {
        auto p=static_cast<char*>(dest);
        while(left) {
            check(!cancel || !cancel->load(),Issue::Stopped);
            auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(deadline-Clock::now()).count();
            check(ms>0,Issue::Stopped);
            pollfd event{port.fd,POLLIN,0};
            int ready=poll(&event,1,cancel?std::min(12,int(ms)):int(ms));
            if(ready<0 && errno==EINTR) continue;
            if(!ready) continue;
            check(ready>0,Issue::Stopped);
            auto n=recv(port.fd,p,left,MSG_DONTWAIT);
            if(n<0 && (errno==EINTR || errno==EAGAIN)) continue;
            check(n>0,Issue::Stopped);
            left-=n;
            p+=n;
        }
    }
    std::vector<char> packet(const double* time,Cancel cancel) {
        uint32_t header[2]{};
        std::vector<char> data;
        try {
            check(pid>0 && (!cancel || !cancel->load()),Issue::Stopped);
            if(time) check(send(port.fd,time,8,MSG_NOSIGNAL|MSG_DONTWAIT)==8,Issue::Stopped);
            auto deadline=Clock::now()+std::chrono::seconds(22);
            receive(header,8,deadline,cancel);
            check(header[1]<=(32u<<20) && (!header[0] || !header[1]),Issue::Limit);
            data.resize(header[1]);
            receive(data.data(),data.size(),deadline,cancel);
        } catch(...) {stop(); throw;}
        if(header[0]) throw Error(header[0]>=10 && header[0]<=22?Issue(header[0]):Issue::Invalid);
        return data;
    }
};
struct Input {
    const std::vector<char>& data;
    size_t pos=0;
    void read(void* p,size_t bytes) {
        check(bytes<=data.size()-pos);
        if(bytes) std::memcpy(p,data.data()+pos,bytes);
        pos+=bytes;
    }
    unsigned number(){uint32_t v;read(&v,sizeof v);return v;}
};
Model decode(const std::vector<char>& data,Cancel cancel) try {
    Input in{data};
    Model m;
    auto& d=m.mesh;
    check(in.number()==0x32535546);
    m.up=in.number();
    in.read(&m.meters,8);
    check(m.up<=2 && std::isfinite(m.meters) && m.meters>=0);
    size_t budget=0,bytes=0,corners=0;
    static3d::Vec lo{},hi{};
    bool first=true;
    while(auto len=in.number()) {
        check(len<=1024 && (bytes+=len)<=1048576 && m.paths.size()<10000,Issue::Limit);
        auto draw=in.number();
        auto& name=m.paths.emplace_back(len,' ');
        in.read(name.data(),len);
        if(!draw) continue;
        check(draw<=3);
        if(draw>=2) {
            auto& out=draw==2?m.points:m.controls;
            unsigned n=in.number();
            check((corners+=n)<=500000,Issue::Limit);
            if(draw==3) {
                unsigned lines=in.number(),closed=in.number(),used=0;
                check(lines<=n/2 && closed<=1);
                for(unsigned j=0;j<lines;++j) {
                    unsigned count=in.number();
                    check(count>=2 && count<=n-used);
                    m.strands.push_back({unsigned(out.size()+used),count,bool(closed)});
                    used+=count;
                }
                check(used==n);
            }
            for(unsigned j=0;j<n;++j) {
                if(!(j%1024)) check(!cancel || !cancel->load(),Issue::Stopped);
                auto& v=out.emplace_back();
                in.read(v.data(),24);
                if(first) {lo=hi=v;first=false;}
                for(int k=0;k<3;++k) {
                    check(std::abs(v[k])<=1e12);
                    lo[k]=std::min(lo[k],v[k]);
                    hi[k]=std::max(hi[k],v[k]);
                }
            }
            continue;
        }
        unsigned faces=in.number(),flags=in.number();
        check(faces<=500000/3 && flags<=31);
        if(faces) ++m.meshes;
        Range range{m.paths.size()-1,d.triangles.size(),0,m.corners.size(),{}, {}, {}};
        m.attributes|=flags&7;
        m.cages+=in.number()!=0;
        for(unsigned i=0;i<faces;++i) {
            check(!cancel || !cancel->load(),Issue::Stopped);
            unsigned n=in.number(),ids[128];
            unsigned group=(flags&8)?in.number():0;
            check(group<=256);
            check(n>=3 && n<=128,Issue::Polygon);
            check((corners+=n)<=500000 && (budget+=n*n)<=50000000,Issue::Limit);
            for(unsigned j=0;j<n;++j) {
                static3d::Vertex v;
                auto& corner=m.corners.emplace_back();
                corner.flags=flags&7;
                in.read(v.p.data(),24);
                in.read(corner.normal.data(),12);
                in.read(corner.st.data(),8);
                in.read(v.color.data(),3);
                if(flags&16) {
                    auto& alt=range.alternate.emplace_back();
                    in.read(alt.data(),8);
                    check(std::isfinite(alt[0]) && std::isfinite(alt[1]));
                }
                for(float x:corner.normal) check(std::isfinite(x) && std::abs(x)<=1.001f);
                for(float x:corner.st) check(std::isfinite(x));
                corner.color=v.color;
                ids[j]=unsigned(d.vertices.size());
                d.add(v,0);
            }
            static3d::polygon(d,ids,n,budget,0);
            range.faces.resize(d.triangles.size()-range.first,i);
            if(flags&8) range.groups.resize(d.triangles.size()-range.first,group);
            ++d.faces;
        }
        range.end=d.triangles.size();
        if(range.end>range.first) m.ranges.push_back(std::move(range));
    }
    m.instances=in.number();
    m.skipped=in.number();
    m.hidden=in.number();
    check(m.instances<=4096 && in.pos==data.size());
    if(!first) {
        if(d.vertices.empty()) {d.low=lo;d.high=hi;}
        for(int k=0;k<3;++k) {
            d.low[k]=std::min(d.low[k],lo[k]);
            d.high[k]=std::max(d.high[k],hi[k]);
        }
    }
    d.colored=true;
    return m;
} catch(const static3d::Error& e) {
    throw Error(e.reason==static3d::Problem::Polygon?Issue::Polygon:Issue::Limit);
}
}
struct Session::Impl {
    Process worker;
    struct Item {double time;size_t bytes;std::shared_ptr<Model> frame;};
    std::deque<Item> recent;
    size_t bytes=0;
};
Session::Session(const std::string& path,Cancel cancel):impl(std::make_unique<Impl>()) {
    bool packaged=path.size()>=5 && !strcasecmp(path.c_str()+path.size()-5,".usdz");
    impl->worker.start(path,packaged);
    auto metadata=impl->worker.packet(nullptr,cancel);
    Input in{metadata};
    in.read(&begin,8); in.read(&end,8); in.read(&rate,8);
    check(begin<=end && std::abs(begin)<=1e10 && std::abs(end)<=1e10 && rate>0 && rate<=1e6);
    auto n=in.number();
    animated=in.number()!=0;
    check(n<=50000,Issue::Limit);
    keys.resize(n);
    in.read(keys.data(),n*8);
    for(size_t i=0;i<keys.size();++i)
        check(keys[i]>=begin && keys[i]<=end && (!i || keys[i]>keys[i-1]));
    if(packaged) {
        auto rows=in.number();
        check(rows && rows<=384,Issue::Limit);
        for(unsigned i=0;i<rows;++i) {
            auto length=in.number();
            check(length && length<=1536,Issue::Limit);
            std::string row(length,' ');
            in.read(row.data(),length);
            check(row.find_first_of("\r\n\0",0,3)==std::string::npos);
            package.push_back(std::move(row));
        }
        auto count=in.number(),bindings=in.number(),enabled=in.number();
        check(count<=127 && bindings<=256 && count+bindings+1==rows && enabled<=1,Issue::Limit);
        images.resize(count);
        size_t total=0;
        if(enabled) for(auto& image:images) {
            unsigned w=in.number(),h=in.number(),alpha=in.number();
            check(w && h && w<=8192 && h<=8192 && w*h<=4194304 && alpha<=1,Issue::Limit);
            check((total+=w*h)<=6*1024*1024,Issue::Limit);
            image.width=w;image.height=h;image.alpha=alpha!=0;
            image.rgba.resize(w*h*4);
            in.read(image.rgba.data(),image.rgba.size());
        }
        for(unsigned i=0;i<bindings;++i) {
            unsigned index=in.number(),channel=in.number(),length=in.number();
            check((index<count || index==127) && channel<=4 && length<=1024,Issue::Limit);
            auto& link=links.emplace_back();
            link.image=index;link.channel=channel;link.mesh.resize(length);
            in.read(link.mesh.data(),length);
            link.group=in.number();link.reason=in.number();link.slot=in.number();
            link.s=in.number();link.t=in.number();
            check(link.group<=256 && link.reason<=5 && link.slot<=1 && link.s<4 && link.t<4);
            check(length>0 && (link.reason>=4)==(index==127));
            in.read(link.matrix.data(),sizeof(double)*6);
            for(double x:link.matrix) check(std::abs(x)<=1e5);
        }
    }
    check(in.pos==metadata.size());
}
Session::~Session()=default;
double Session::step(double time,int direction) const {
    if(direction>0) {
        auto it=std::upper_bound(keys.begin(),keys.end(),time);
        return it==keys.end()?end:*it;
    }
    auto it=std::lower_bound(keys.begin(),keys.end(),time);
    return it==keys.begin()?begin:*--it;
}
std::shared_ptr<Model> Session::sample(double time,Cancel cancel) {
    check(time>=begin && time<=end);
    for(auto& item:impl->recent) if(item.time==time) {++hits;return item.frame;}
    ++reads;
    auto frame=std::make_shared<Model>(decode(impl->worker.packet(&time,cancel),cancel));
    if(!animated || begin==end) impl->worker.stop();
    size_t bytes=frame->corners.capacity()*sizeof(Sample)
        +frame->mesh.vertices.capacity()*sizeof(static3d::Vertex)
        +frame->mesh.triangles.capacity()*sizeof(std::array<unsigned,3>)
        +(frame->points.capacity()+frame->controls.capacity())*sizeof(static3d::Vec)
        +frame->strands.capacity()*sizeof(Strand)
        +frame->ranges.capacity()*sizeof(Range)
        +frame->paths.capacity()*sizeof(std::string);
    for(auto& r:frame->ranges)
        bytes+=(r.groups.capacity()+r.faces.capacity())*sizeof(unsigned)+r.alternate.capacity()*sizeof(std::array<float,2>);
    for(auto& path:frame->paths) bytes+=path.capacity()+1;
    constexpr size_t budget=32u<<20;
    while(!impl->recent.empty() && (impl->recent.size()>=4 || impl->bytes+bytes>budget)) {
        impl->bytes-=impl->recent.front().bytes;
        impl->recent.pop_front();
    }
    if(bytes<=budget) {
        impl->recent.push_back({time,bytes,frame});
        impl->bytes+=bytes;
    }
    return frame;
}
Model load(const std::string& path) {
    Session session(path);
    return std::move(*session.sample(session.begin));
}
}
