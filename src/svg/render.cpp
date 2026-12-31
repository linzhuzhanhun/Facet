#include "internal.h"
#include <cairo.h>
#include <memory>

namespace svg {
namespace {
struct Canvas {
    std::unique_ptr<cairo_surface_t,decltype(&cairo_surface_destroy)> surface;
    std::unique_ptr<cairo_t,decltype(&cairo_destroy)> context;
    explicit Canvas(cairo_surface_t* s):surface(s,cairo_surface_destroy),context(cairo_create(s),cairo_destroy) {}
    void check() {
        require(!cairo_status(context.get()) && !cairo_surface_status(surface.get()),Issue::Render);
    }
};
void set(cairo_t* c,Matrix m) {
    cairo_matrix_t a{m.a,m.b,m.c,m.d,m.x,m.y};
    cairo_set_matrix(c,&a);
}
void path(cairo_t* c,const Shape& shape) {
    for(auto& cmd:shape.path) {
        auto a=cmd.p,b=cmd.q,d=cmd.r;
        switch(cmd.op) {
            case 'M':cairo_move_to(c,a.x,a.y);break;
            case 'L':cairo_line_to(c,a.x,a.y);break;
            case 'C':cairo_curve_to(c,a.x,a.y,b.x,b.y,d.x,d.y);break;
            case 'Z':cairo_close_path(c);break;
        }
    }
}
void paint(cairo_t* c,Paint p) {
    cairo_set_source_rgba(c,(p.rgb>>16)/255.,((p.rgb>>8)&255)/255.,(p.rgb&255)/255.,p.alpha);
}
}
void bounds(Document& doc) {
    Canvas canvas(cairo_image_surface_create(CAIRO_FORMAT_ARGB32,1,1));
    auto c=canvas.context.get();
    double extent=std::max(doc.width,doc.height);
    bool first=true;
    size_t work=0;
    for(auto& shape:doc.shapes) {
        auto& st=shape.style;
        auto m=st.matrix;
        auto checkPoint=[&](Point p) {
            auto q=m(p);
            require(std::abs(q.x)<=extent*4 && std::abs(q.y)<=extent*4,Issue::Limit);
        };
        bool drawable=false;
        size_t cost=0;
        for(auto& op:shape.path) {
            cost+=op.op=='C'?8:1;
            if(op.op!='Z') checkPoint(op.p);
            if(op.op=='C') {checkPoint(op.q);checkPoint(op.r);}
            drawable|=op.op=='L'||op.op=='C';
        }
        require(drawable,Issue::Empty);
        if(st.stroke.rgb>=0) require(st.width*std::max(std::hypot(m.a,m.b),std::hypot(m.c,m.d))*st.miter<=extent*8,Issue::Limit);
        work+=cost*cost;
        require(work<=8000000,Issue::Limit);
        // Measure in normalized page space to preserve subpixel drawings.
        double factor=10000/extent;
        set(c,{factor*m.a,factor*m.b,factor*m.c,factor*m.d,factor*m.x,factor*m.y});
        path(c,shape);
        cairo_identity_matrix(c);
        Bounds b;
        cairo_path_extents(c,&b.x0,&b.y0,&b.x1,&b.y1);
        canvas.check();
        cairo_new_path(c);
        b={b.x0/factor,b.y0/factor,b.x1/factor,b.y1/factor};
        if(first) {doc.bounds=b;first=false;}
        auto& box=doc.bounds;
        box={std::min(box.x0,b.x0),std::min(box.y0,b.y0),std::max(box.x1,b.x1),std::max(box.y1,b.y1)};
    }
}
std::vector<uint32_t> render(const Document& doc,Camera cam) {
    std::vector<uint32_t> pixels(width*height);
    Canvas canvas(cairo_image_surface_create_for_data(reinterpret_cast<unsigned char*>(pixels.data()),
        CAIRO_FORMAT_ARGB32,width,height,width*4));
    auto c=canvas.context.get();
    paint(c,{0x30363e});cairo_paint(c);
    Matrix camera{cam.scale,0,0,cam.scale,cam.x,cam.y};
    set(c,camera);
    cairo_rectangle(c,0,0,doc.width,doc.height);
    cairo_clip(c);
    paint(c,{0xffffff});cairo_paint(c);
    for(auto& shape:doc.shapes) {
        auto& st=shape.style;
        auto m=st.matrix;
        set(c,{m.a*cam.scale,m.b*cam.scale,m.c*cam.scale,m.d*cam.scale,
               m.x*cam.scale+cam.x,m.y*cam.scale+cam.y});
        path(c,shape);
        if(st.fill.rgb>=0) {
            paint(c,st.fill);
            cairo_set_fill_rule(c,st.evenOdd?CAIRO_FILL_RULE_EVEN_ODD:CAIRO_FILL_RULE_WINDING);
            cairo_fill_preserve(c);
        }
        if(st.stroke.rgb>=0 && st.width>0) {
            paint(c,st.stroke);
            cairo_set_line_width(c,st.width);
            cairo_set_line_cap(c,cairo_line_cap_t(st.cap));
            cairo_set_line_join(c,cairo_line_join_t(st.join));
            cairo_set_miter_limit(c,st.miter);
            cairo_stroke(c);
        } else cairo_new_path(c);
    }
    cairo_surface_flush(canvas.surface.get());
    canvas.check();
    return pixels;
}
}
