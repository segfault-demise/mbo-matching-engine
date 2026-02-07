#pragma once
#include "../../compat/compat.h"
#pragma once


namespace refdata {

/* =======================
   Basic instrument types
   ======================= */

using InstID = int64_t;

/* =======================
   Instrument
   ======================= */

struct Instrument {
    InstID m_id{0};

    InstID zanskarID() const {
        return m_id;
    }
};

/* =======================
   InstrumentInfo
   ======================= */

struct InstrumentInfo {
    Instrument m_inst;

    const Instrument& inst() const {
        return m_inst;
    }
};

/* =======================
   ExchInstrumentInfo
   ======================= */

struct ExchInstrumentInfo {
    Instrument m_inst;

    const Instrument& inst() const {
        return m_inst;
    }
};

} // namespace refdata
