#pragma once

#include "c:\Users\manas\orderbook\compat\compat.h"

/*
 * Minimal EnumHelper + boost::mp11 compatibility layer
 * Uses global BookSide (as defined in compat.h)
 */

/* =======================
   EnumHelper
   ======================= */

template <typename Enum>
struct EnumHelper;

/* BookSide specialization */
template <>
struct EnumHelper<BookSide> {
    struct values_t {};
};

/* =======================
   boost::mp11::mp_for_each
   ======================= */

namespace boost {
namespace mp11 {

/*
 * Minimal mp_for_each replacement.
 * Iterates explicitly over BookSide values.
 */
template <typename ValuesT, typename Func>
inline void mp_for_each(Func&& f) {
    f(BookSide::bid);
    f(BookSide::ask);
}

} // namespace mp11
} // namespace boost
