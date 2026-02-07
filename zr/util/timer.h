#pragma once
#include "../../compat/compat.h"

using Time = int64_t;

struct Timer {
    static Time getTimeRtdsc() { return 0; }
};

inline Time shrink(Time t) { return t; }
