#pragma once
#include "../../compat/compat.h"

struct Environment {
    static Environment* get() {
        static Environment e;
        return &e;
    }

    int64_t getSessionStartTimeInt() const {
        return 1;  // must be non-zero
    }
};
