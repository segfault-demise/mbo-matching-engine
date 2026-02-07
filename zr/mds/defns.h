#pragma once

#include <cstdint>

namespace mds {

/* ============================
   Order book configuration
   ============================ */

constexpr int ORDER_BOOK_SIZE   = 10;
constexpr int ORDER_BOOK_BUFFER = 32;

} // namespace mds
#pragma once
#include <unordered_map>
#include <string>
#undef ORDER_BOOK_SIZE
#undef ORDER_BOOK_BUFFER

 constexpr int ORDER_BOOK_SIZE   = 10;
 constexpr int ORDER_BOOK_BUFFER = 32;

