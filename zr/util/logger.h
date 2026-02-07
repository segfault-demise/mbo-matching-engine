#pragma once
#include "../../compat/compat.h"

struct Logger {
    template<typename T>
    Logger& operator<<(const T&) { return *this; }
};

static Logger ZR_INFO;
