
#pragma once
#include "../../compat/compat.h"

// Common base macros / attributes used across codebase
#pragma once

/* =======================
   Global order book constants
   ======================= */

#define ORDER_BOOK_SIZE 10
#define ORDER_BOOK_BUFFER 64

#define ZR_FORCE_INLINE inline
#define ZR_NO_INLINE __attribute__((noinline))

#define ZR_UNUSED(x) (void)(x)

// Likely / unlikely hints (already safe if duplicated)
#ifndef ZR_LIKELY
#define ZR_LIKELY(x) (x)
#endif

#ifndef ZR_UNLIKELY
#define ZR_UNLIKELY(x) (x)
#endif
