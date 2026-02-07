#pragma once
#include "../../compat/compat.h"

struct utc_nanos_t {
    int64_t m_val{0};
    int64_t nanos_ref() const { return m_val; }
};
