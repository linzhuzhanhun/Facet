#pragma once
#include "../obj/model.h"
namespace dae {
enum class Issue { Invalid, Unsupported, Limit, Unsafe, Disabled };
struct Failure:std::runtime_error {
    Issue reason;
    explicit Failure(Issue e):std::runtime_error("COLLADA"),reason(e){}
};
obj::Model load(const std::string& path);
}
