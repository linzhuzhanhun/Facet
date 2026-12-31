// Private implementation included by import.cpp after cgltf.
namespace gltf {
namespace fs=std::filesystem;
using Text=std::string_view;
inline void require(bool ok,Issue reason=Issue::Data) {if(!ok) throw Error(reason);}
inline Bytes read(const fs::path& path,size_t& budget) {
    require(fs::is_regular_file(path),Issue::External);
    auto size=fs::file_size(path);
    require(size && size<=budget && size<=(64u<<20),Issue::Limit);
    budget-=size;
    Bytes bytes(size);
    std::ifstream f(path,std::ios::binary);
    require(f.read((char*)bytes.data(),size) && f.peek()==EOF && !f.bad(),Issue::External);
    return bytes;
}
inline uint32_t u32(const unsigned char* p) {
    return p[0]|(unsigned(p[1])<<8)|(unsigned(p[2])<<16)|(unsigned(p[3])<<24);
}
struct Input {
    fs::path root;
    size_t remaining=128u<<20, memory=64u<<20;
    Bytes source;
    std::vector<Bytes> buffers;
    const unsigned char *bin=nullptr;
    size_t length=0;
    std::unique_ptr<cgltf_data,decltype(&cgltf_free)> data{nullptr,cgltf_free};
    explicit Input(const fs::path& file):root(file.parent_path()),source(read(file,remaining)) {
        auto p=source.data();
        size_t size=source.size();
        auto ext=file.extension().u8string();
        for(char& c:ext)c=char(std::tolower((unsigned char)c));
        if(ext==".glb") {
            require(size>=20 && u32(p)==0x46546c67 && u32(p+4)==2 && u32(p+8)==size);
            size_t json=u32(p+12);
            require(json && json%4==0 && json<=size-20 && u32(p+16)==0x4e4f534a);
            if(size>json+20) {
                require(size>=json+28);
                length=u32(p+20+json);
                require(length%4==0 && length==size-json-28 && u32(p+24+json)==0x004e4942);
                bin=p+28+json;
            }
            p+=20;size=json;
        }
        require(size<=(16u<<20),Issue::Limit);
        bool quoted=false;
        int depth=0;
        for(size_t i=0;i<size;i++) {
            auto c=p[i];require(c!=0);
            if(quoted && c=='\\') {require(++i<size && p[i]);continue;}
            if(c=='"') quoted=!quoted;
            else if(!quoted && (c=='{'||c=='[')) require(++depth<=64,Issue::Limit);
            else if(!quoted && (c=='}'||c==']')) require(--depth>=0);
        }
        require(!depth && !quoted);
        cgltf_options o{};
        o.type=cgltf_file_type_gltf;
        o.memory.user_data=&memory;
        o.memory.alloc_func=[](void* ptr,size_t n)->void*{
            auto& left=*static_cast<size_t*>(ptr);
            if(n>left)return nullptr;
            left-=n;return std::malloc(n?n:1);
        };
        o.memory.free_func=[](void*,void* ptr){std::free(ptr);};
        cgltf_data* doc=nullptr;
        badNumber=false;
        auto result=cgltf_parse(&o,p,size,&doc);
        require(result==cgltf_result_success,result==cgltf_result_out_of_memory?Issue::Limit:Issue::Data);
        data.reset(doc);
        require(!badNumber);
        require(doc->asset.version && Text(doc->asset.version)=="2.0");
        require(!doc->extensions_required_count,Issue::Extension);
        require(doc->nodes_count<=10000 && doc->accessors_count<=32768 && doc->buffers_count<=64 &&
            doc->images_count<=64 && doc->materials_count<=2048 && doc->meshes_count<=4096,Issue::Limit);
        for(size_t i=0;i<doc->nodes_count;i++) {
            int n=0;
            for(auto parent=doc->nodes[i].parent;parent;parent=parent->parent)
                require(++n<=64,Issue::Limit);
        }
        for(size_t i=0;i<doc->buffer_views_count;i++) {
            auto& v=doc->buffer_views[i];
            require(!v.has_meshopt_compression,Issue::Extension);
            require(v.buffer && v.size && v.offset<=v.buffer->size && v.size<=v.buffer->size-v.offset &&
                (!v.stride || (v.stride>=4 && v.stride<=252 && v.stride%4==0)));
        }
        for(size_t i=0;i<doc->accessors_count;i++) {
            auto& a=doc->accessors[i];
            auto v=a.buffer_view;
            require(!a.is_sparse && v,Issue::Layout);
            auto width=cgltf_component_size(a.component_type),elem=cgltf_calc_size(a.type,a.component_type);
            require(a.count && a.count<=1000000 && width && elem && a.stride>=elem &&
                a.stride%width==0 && a.offset%width==0 && v->offset%width==0 &&
                a.offset<=v->size && elem<=v->size-a.offset &&
                a.count-1<=(v->size-a.offset-elem)/a.stride,Issue::Layout);
        }
        require(cgltf_validate(doc)==cgltf_result_success);
        buffers.resize(doc->buffers_count);
        for(size_t i=0;i<doc->buffers_count;i++) {
            auto& b=doc->buffers[i];
            require(b.size && b.size<=64u<<20,Issue::Limit);
            if(!b.uri) {
                require(!i && bin && length>=b.size && length-b.size<=3);
                b.data=const_cast<unsigned char*>(bin);
            } else {
                require(i || !bin);
                buffers[i]=uri(b.uri,false);
                require(buffers[i].size()==b.size);
                b.data=buffers[i].data();
            }
        }
    }
    Bytes uri(Text name,bool image) {
        if(name.substr(0,5)=="data:") {
            auto i=name.find(',');
            require(i!=name.npos);
            auto prefix=name.substr(0,i);
            require(image?(prefix=="data:image/png;base64" || prefix=="data:image/jpeg;base64"):
                (prefix=="data:application/octet-stream;base64" || prefix=="data:application/gltf-buffer;base64"),Issue::External);
            name.remove_prefix(i+1);
            require(!name.empty() && name.size()%4==0);
            size_t pad=name.back()=='='?(name[name.size()-2]=='='?2:1):0;
            size_t len=name.size()/4*3-pad;
            require(len<=remaining,Issue::Limit);remaining-=len;
            Bytes bytes;bytes.reserve(len);
            unsigned value=0,bits=0;
            for(char c:name.substr(0,name.size()-pad)) {
                int d=c>='A'&&c<='Z'?c-'A':c>='a'&&c<='z'?c-'a'+26:
                    c>='0'&&c<='9'?c-'0'+52:c=='+'?62:c=='/'?63:-1;
                require(d>=0);value=(value<<6)|unsigned(d);bits+=6;
                if(bits>=8) {bits-=8;bytes.push_back((unsigned char)(value>>bits));}
            }
            require(bytes.size()==len && !(value&((1u<<bits)-1)));
            return bytes;
        }
        require(!name.empty() && name.size()<=1024 && name.find('\\')==name.npos,Issue::External);
        std::string decoded;
        for(size_t i=0;i<name.size();i++) {
            unsigned char c=name[i];
            if(c=='%') {
                require(i+2<name.size(),Issue::External);
                auto end=name.data()+i+3;
                auto rc=std::from_chars(end-2,end,c,16);
                require(rc.ec==std::errc{} && rc.ptr==end,Issue::External);
                i+=2;
            }
            require(c>=32 && c!=127 && c!=':' && c!='\\' && c!='?' && c!='#',Issue::External);
            decoded+=char(c);
        }
        auto rel=fs::u8path(decoded);
        require(!rel.has_root_path() && rel.has_filename(),Issue::External);
        auto path=root;
        for(auto& part:rel) {
            if(part==".") continue;
            auto token=part.u8string();
            require(!token.empty() && token.back()!='.' && token.back()!=' ',Issue::External);
            path/=part;
            require(!fs::is_symlink(fs::symlink_status(path)),Issue::External);
        }
        return read(path,remaining);
    }
};
}
