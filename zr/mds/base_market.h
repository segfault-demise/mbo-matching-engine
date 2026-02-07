#pragma once
#include "../../compat/compat.h"
#include "../refdata/base.h"
#include "../mds/exch/nse/mkt_packet.h"
#include "../util/utc_nanos.h"


ZR_MDS_BEGIN

/* =======================
   Helper types
   ======================= */

using book_size_t = int;

/* =======================
   BookListenerType
   ======================= */

enum class BookListenerType {
    strategy,
    market
};

/* =======================
   BaseBookListener
   ======================= */
   class BaseBookListener {
    protected:
        BookListenerType m_type;
        const refdata::InstrumentInfo& m_inst;
    
    public:
        BaseBookListener(BookListenerType type,
                         const refdata::InstrumentInfo& inst)
            : m_type(type), m_inst(inst) {}
    
        virtual ~BaseBookListener() = default;
    
        /* ---- snapshot writers ---- */
        virtual void write_l1_snapshot(l1_snapshot& snapshot) = 0;
        virtual void write_half_book(BookSide side,
                                     NumLevels num_levels,
                                     Level* level_arr) = 0;
        virtual std::vector<lx_snapshot>
        get_snapshots(NumLevels num_levels) = 0;
    
        /* ---- book access ---- */
        virtual const OrderBook& get_order_book_ref() const = 0;
        virtual const Level*
        get_level_ref(BookSide side, book_size_t i) const = 0;
    
        /* ---- tick access ---- */
        virtual const exch::nse::MktDataPacket& tick_info() = 0;
        virtual utc_nanos_t get_exchange_timestamp() = 0;
    
        /* ---- state ---- */
        virtual bool book_in_cross_state() const = 0;
    };
ZR_MDS_END