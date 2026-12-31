// Private glTF evaluator. All accessors borrow the bounded Input retained by Model.
using Matrix=std::array<float,16>;
using Palette=std::vector<Matrix>;
Palette palette(cgltf_node* node,cgltf_node* original,cgltf_node* pose) {
    Palette result;
    auto skin=node->skin;
    if(!skin) return result;
    auto bind=skin->inverse_bind_matrices;
    require(skin->joints_count && skin->joints_count<=1024,Issue::Limit);
    if(bind) {
        checkType(bind,cgltf_type_mat4);
        require(bind->count>=skin->joints_count);
    }
    for(size_t i=0;i<skin->joints_count;i++) {
        Matrix world{},m{};
        cgltf_node_transform_world(pose+(skin->joints[i]-original),world.data());
        if(bind) {
            Matrix b{};
            require(cgltf_accessor_read_float(bind,i,b.data(),16));
            require(b[3]==0 && b[7]==0 && b[11]==0 && b[15]==1);
            for(int c=0;c<4;c++) for(int r=0;r<4;r++) for(int k=0;k<4;k++)
                m[4*c+r]+=world[4*k+r]*b[4*c+k];
        } else m=world;
        for(float f:m) require(std::isfinite(f));
        result.push_back(m);
    }
    return result;
}
struct Geometry {
    A *position=nullptr,*normal=nullptr,*joints=nullptr,*weights=nullptr;
    explicit Geometry(cgltf_primitive& p) {
        for(size_t i=0;i<p.attributes_count;i++) {
            auto a=p.attributes[i];
            auto set=[&](A*& dst){require(!dst && a.data);dst=a.data;};
            switch(a.type) {
            case cgltf_attribute_type_position:set(position);break;
            case cgltf_attribute_type_normal:set(normal);break;
            case cgltf_attribute_type_joints:set(joints);break;
            case cgltf_attribute_type_weights:set(weights);break;
            default:break;
            }
        }
        require(bool(joints)==bool(weights));
        if(joints) {
            checkType(weights,cgltf_type_vec4,true);
            require(joints->type==cgltf_type_vec4 && !joints->normalized &&
                (joints->component_type==cgltf_component_type_r_8u ||
                 joints->component_type==cgltf_component_type_r_16u),Issue::Layout);
        }
    }
    Transform skin(size_t k,const Palette& bones) const {
        require(joints && weights);
        auto ids=value(joints,k),w=value(weights,k);
        Matrix blend{};
        double sum=0;
        for(int i=0;i<4;i++) {
            require(ids[i]>=0 && ids[i]<bones.size() && w[i]>=0 && w[i]<=1);
            sum+=w[i];
            for(int j=0;j<16;j++) blend[j]+=w[i]*bones[size_t(ids[i])][j];
        }
        require(std::abs(sum-1)<.01);
        for(auto& f:blend) f=float(f/sum);
        return Transform(blend.data());
    }
};
void validateClips(cgltf_data& d,Scene& scene) {
    require(d.animations_count<=256,Issue::Limit);
    for(size_t i=0;i<d.animations_count;i++) {
        auto& clip=d.animations[i];
        std::vector<unsigned> used(d.nodes_count);
        double duration=0;
        for(size_t j=0;j<clip.channels_count;j++) {
            auto& ch=clip.channels[j];
            auto path=ch.target_path;
            auto node=ch.target_node;
            require(node && !node->has_matrix && (path==cgltf_animation_path_type_translation ||
                path==cgltf_animation_path_type_rotation || path==cgltf_animation_path_type_scale),Issue::Animated);
            auto& mask=used[node-d.nodes];
            require(!(mask&(1u<<path)));mask|=1u<<path;
            auto& s=*ch.sampler;
            require(s.interpolation==cgltf_interpolation_type_step ||
                s.interpolation==cgltf_interpolation_type_linear,Issue::Animated);
            checkType(s.input,cgltf_type_scalar);
            bool rotation=path==cgltf_animation_path_type_rotation;
            checkType(s.output,rotation?cgltf_type_vec4:cgltf_type_vec3);
            require(s.input->count==s.output->count);
            scene.keys+=s.input->count;
            require(scene.keys<=1000000,Issue::Limit);
            double last=-1;
            for(size_t k=0;k<s.input->count;k++) {
                double t=value(s.input,k)[0];
                require(t>=0 && t>last && t<=86400);
                last=t;
                auto v=value(s.output,k);
                if(rotation) {
                    double norm=0;for(auto f:v)norm+=f*f;
                    require(std::abs(norm-1)<.001);
                }
            }
            duration=std::max(duration,last);
        }
        require(duration>0,Issue::Animated);
        scene.actions.push_back({label(clip.name),duration});
    }
    scene.clips=scene.actions.size();
}
void apply(const cgltf_animation_channel& ch,double t,cgltf_node& n) {
    auto& s=*ch.sampler;
    size_t l=0,h=s.input->count;
    while(l<h) {
        auto m=(l+h)/2;
        if(value(s.input,m)[0]<=t) l=m+1;else h=m;
    }
    auto a=value(s.output,l?l-1:0);
    bool rot=ch.target_path==cgltf_animation_path_type_rotation;
    if(l && l<s.input->count && s.interpolation==cgltf_interpolation_type_linear) {
        double start=value(s.input,l-1)[0],u=(t-start)/(value(s.input,l)[0]-start);
        auto b=value(s.output,l);
        double x=1-u,y=u;
        if(rot) {
            double dot=0;for(int i=0;i<4;i++)dot+=double(a[i])*b[i];
            if(dot<0) {dot=-dot;for(auto& f:b)f=-f;}
            if(dot<.9995) {
                double angle=std::acos(dot);
                x=std::sin(x*angle)/std::sin(angle);
                y=std::sin(y*angle)/std::sin(angle);
            }
        }
        for(int i=0;i<4;i++)a[i]=float(x*a[i]+y*b[i]);
    }
    if(rot) {
        double norm=0;for(auto f:a)norm+=f*f;
        for(int i=0;i<4;i++)n.rotation[i]=float(a[i]/std::sqrt(norm));
    } else std::copy_n(a.begin(),3,ch.target_path==cgltf_animation_path_type_scale?n.scale:n.translation);
}
