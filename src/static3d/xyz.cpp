#include "text.h"

namespace static3d {
Data xyz(std::istream& in,bool rgb) {
    Reader r(in);
    Data d;
    r.require();
    auto& w=r.words;
    if (w[0]=="x" || w[0]=="X") {
        constexpr std::string_view names[]={"x","y","z","r","g","b"};
        if (w.size()!=6 && (rgb || w.size()!=3)) r.fail(Problem::XyzLayout);
        for (size_t i=0;i<w.size();++i)
            if (w[i].size()!=1 || (w[i][0]!=names[i][0] && w[i][0]!=names[i][0]-32))
                r.fail(Problem::XyzLayout);
        rgb=w.size()==6;
        r.require();
    }
    d.format=rgb?"XYZ RGB":"XYZ";
    d.colored=rgb;
    do {
        if (w.size()!=(rgb?6u:3u)) r.fail(Problem::XyzLayout);
        d.add(r.vertex(),r.line);
    } while (r.next());
    return d;
}
}
