#pragma once
#include "../../compat/compat.h"

// minimal helper used only for type utilities in mbo_v2
namespace meta {

template <typename T>
constexpr bool bool_if(bool cond, bool value) {
    return cond ? value : true;
}

template <typename T>
T& remove_const(const T& t) {
    return const_cast<T&>(t);
}

} // namespace meta
