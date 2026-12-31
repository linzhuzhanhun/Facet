#pragma once
#include <optional>
namespace lengths {
inline constexpr int count=5;
inline constexpr double meters[count]={1,.01,.001,.0254,.3048};
inline constexpr const char* symbols[count]={"m","cm","mm","in","ft"};
inline constexpr const char* names[count]={"米 m","厘米 cm","毫米 mm","英寸 in","英尺 ft"};
struct Units {
    int display=0,assumed=0;
    double scale(std::optional<double> source)const{return source.value_or(meters[assumed])/meters[display];}
    const char* symbol()const{return symbols[display];}
};
}
