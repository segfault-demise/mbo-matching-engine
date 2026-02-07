#pragma once
#include "../../compat/compat.h"

// simple alias to STL containers
template <typename K, typename V, typename H = std::hash<K>, typename E = std::equal_to<K>>
using unordered_map = std::unordered_map<K, V, H, E>;
