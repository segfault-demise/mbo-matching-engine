#pragma once
#include "../../compat/compat.h"

namespace refdata {

enum class category_type {
    STOCKS,
    OTHER
};

struct InstrInfo {
    category_type m_category{category_type::OTHER};
};

struct RefDataHelper {
    static RefDataHelper& singleton() {
        static RefDataHelper r;
        return r;
    }

    InstrInfo getInstrInfo(int) const {
        return {};
    }
};

} // namespace refdata

// 🔑 ADD THESE TWO LINES
using category_type = refdata::category_type;
