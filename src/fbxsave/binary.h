// Included inside placement::fbxsave. Only touch existing 7400/7500 double slots.
struct BinarySlots {
    std::string& data;
    size_t at=23, slots[3]{};
    unsigned headers=0,versions=0,nodes=0,objects=0,models=0,properties=0;
    std::string_view take(size_t n,size_t end) {
        require(at<=end && n<=end-at);
        auto p=at;at+=n;
        return std::string_view(data).substr(p,n);
    }
    unsigned word(size_t end) {
        unsigned v=0,i=0;
        for(unsigned char c:take(4,end)) {v|=unsigned(c)<<i;i+=8;}
        return v;
    }
    unsigned version;
    explicit BinarySlots(std::string& bytes):data(bytes) {
        require(data.size()>=27 && data.compare(20,3,"\0\x1a\0",3)==0);
        version=word(data.size());
        require(version==7400 || version==7500);
    }
    unsigned nodeWord(size_t limit) {
        // The 16 MiB cap excludes any nonzero upper word, even on 32-bit hosts.
        unsigned lo=word(limit);
        if(version==7500) require(word(limit)==0);
        return lo;
    }
    void property(unsigned count,size_t end) {
        auto field=[&](){require(take(1,end)=="S");return take(word(end),end);};
        auto key=field();
        if(key=="DefaultAttributeIndex" || key=="InheritType") {
            require(count==5 && field()==(key=="InheritType"?"enum":"int") &&
                field()==(key=="InheritType"?"":"Integer") && field().empty() &&
                take(1,end)=="I" && word(end)==unsigned(key=="InheritType"));
        } else {
            int k=key=="Lcl Translation"?0:key=="Lcl Rotation"?1:key=="Lcl Scaling"?2:-1;
            require(k>=0 && !slots[k] && count==7 && field()==key && field().empty() && field()=="A");
            slots[k]=at;
            for(int j=0;j<3;j++) require(take(9,end)[0]=='D');
        }
        require(at==end);
    }
    // Validate absolute offsets and property regions throughout, including skipped subtrees.
    enum Path { Root,Header,Objects,Model,Props,Other };
    void walk(size_t limit,Path path,int depth=0) {
        require(depth<=32);
        while(at<limit) {
            require(++nodes<=100000);
            auto end=nodeWord(limit),count=nodeWord(limit),len=nodeWord(limit);
            unsigned n=(unsigned char)take(1,limit)[0];
            if(!end) {
                require(!n && !count && !len && (path==Root || at==limit));
                return;
            }
            require(end<=limit && n && count<=len);
            auto name=take(n,end);
            require(len<=end-at);
            auto stop=at+len;
            Path next=Other;
            if(path==Root && name=="FBXHeaderExtension") {++headers;next=Header;}
            if(path==Header && name=="FBXVersion") {
                ++versions;
                require(count==1 && len==5 && stop==end && take(1,stop)=="I" && word(stop)==version);
            }
            if(path==Root && name=="Objects") {++objects;next=Objects;}
            if(path==Objects && name=="Model") {++models;next=Model;}
            if(path==Model && name=="Properties70") {++properties;next=Props;require(!count && !len);}
            if(path==Props) {
                require(name=="P" && stop==end);
                property(count,stop);
            } else at=stop;
            if(at<end) walk(end,next,depth+1);
        }
        require(false);
    }
    void validate() {
        walk(data.size(),Root);
        require(headers==1 && versions==1 && objects==1 && models==1 && properties==1 && data.size()-at>=161 &&
            data.size()-at<=176 && data.size()%16==12);
        require(take(16,data.size())=="\xfa\xbc\xab\x09\xd0\xc8\xd4\x66\xb1\x76\xfb\x83\x1c\xf7\x26\x7e");
        while(at<data.size()-140) require(data[at++]==0);
        require(at==data.size()-140);
        require(word(data.size())==version && data.compare(data.size()-16,16,
            "\xf8\x5a\x8c\x6a\xde\xf5\xd9\x7e\xec\xe9\x0c\xe3\x75\x8f\x29\x0b")==0);
        while(at<data.size()-16) require(data[at++]==0);
    }
    void apply(const ufbx_matrix& m) {
        static_assert(sizeof(double)==8 && std::numeric_limits<double>::is_iec559);
        // A rotation times positive diagonal scale has orthogonal columns.
        // Reject shear before decomposition can silently project it away.
        const auto det=ufbx_matrix_determinant(&m);
        require(std::isfinite(det) && det>0,Issue::Shear);
        ufbx_vec3 axes[3];
        double length[3];
        for(int i=0;i<3;i++) {
            auto p=m.cols[i];
            length[i]=std::hypot(p.x,p.y,p.z);
            require(std::isfinite(length[i]) && length[i]>0,Issue::Shear);
            axes[i]={p.x/length[i],p.y/length[i],p.z/length[i]};
            for(int j=0;j<i;j++) {
                auto a=axes[i],b=axes[j];
                require(std::abs(a.x*b.x+a.y*b.y+a.z*b.z)<=1e-13,Issue::Shear);
            }
        }
        auto t=ufbx_matrix_to_transform(&m);
        auto rot=ufbx_quat_to_euler(t.rotation,UFBX_ROTATION_ORDER_XYZ);
        t.rotation=ufbx_euler_to_quat(rot,UFBX_ROTATION_ORDER_XYZ);
        auto rebuilt=ufbx_transform_to_matrix(&t);
        for(int i=0;i<9;i++)
            require(std::abs(rebuilt.v[i]-m.v[i])<=length[i/3]*1e-12,Issue::Shear);
        ufbx_vec3 values[]={t.translation,rot,t.scale};
        for(int i=0;i<3;i++) for(int j=0;j<3;j++) {
            double v=values[i].v[j];
            require(std::isfinite(v));
            if(!slots[i]) {require(closeEnough(v,i==2?1.:0.));continue;}
            uint64_t bits;
            std::memcpy(&bits,&v,8);
            for(int b=0;b<8;b++) data[slots[i]+9*j+1+b]=char((bits>>(8*b))&255);
        }
    }
};
