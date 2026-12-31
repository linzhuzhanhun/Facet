#pragma once
#include "../obj/model.h"
namespace three_ds {
enum class Issue { Data,Limit,Unsupported,Path };
struct Error:std::runtime_error {
    Issue reason;
    explicit Error(Issue why):std::runtime_error("3DS"),reason(why){}
};
obj::Model load(const std::string& path);
}
