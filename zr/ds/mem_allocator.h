#pragma once
#include <memory>

template <typename T>
using SingleObjectAllocator = std::allocator<T>;
