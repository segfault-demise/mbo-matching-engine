#include <iostream>
#include <vector>
#include <chrono>

#include "zr/util/base_defines.h"
#include "mbo_v2.h"
#include "zr/mds/mds_objects.h"

using namespace mds;
using namespace mbo_v2;

// ------------------------------------------------------------
// Dummy listener (required by engine, but unused for now)
// ------------------------------------------------------------
class DummyListener final : public BaseBookListener {
public:
    explicit DummyListener(const refdata::InstrumentInfo& inst)
        : BaseBookListener(BookListenerType::market, inst) {}

    void write_l1_snapshot(l1_snapshot&) override {}
    void write_half_book(BookSide, NumLevels, Level*) override {}

    std::vector<lx_snapshot> get_snapshots(NumLevels) override {
        return {};
    }

    const mds::OrderBook& get_order_book_ref() const override {
        static mds::OrderBook dummy;
        return dummy;
    }

    const Level* get_level_ref(BookSide, book_size_t) const override {
        return nullptr;
    }

    const exch::nse::MktDataPacket& tick_info() override {
        static exch::nse::MktDataPacket dummy;
        return dummy;
    }

    utc_nanos_t get_exchange_timestamp() override {
        return utc_nanos_t{0};
    }

    bool book_in_cross_state() const override {
        return false;
    }
};

// ------------------------------------------------------------
// Timestamp helper
// ------------------------------------------------------------
static utc_nanos_t now_ts() {
    using namespace std::chrono;
    return utc_nanos_t{
        duration_cast<nanoseconds>(
            system_clock::now().time_since_epoch()
        ).count()
    };
}

// ------------------------------------------------------------
// MAIN
// ------------------------------------------------------------
int main() {
    std::cout << "=== MBO Matching Engine Simulation ===\n";

    // Instrument setup
    refdata::InstrumentInfo inst_info{};
    inst_info.m_inst.m_id = 12345;

    DummyListener listener(inst_info);

    // Global config
    mds::s_app_info.set_use_crossing_logic(true);
    mds::s_app_info.set_use_proxy_exch_sim(false);
    mds::s_app_info.set_is_sim(true);

    // Construct book
    BookMBO book(
        inst_info,
        Delegate<void()>{}
    );

    // ========================================================
    // TEST 1: Seed book
    // ========================================================
    std::cout << "\n[TEST 1] Seed book\n";

    book.add_order(now_ts(), BookSide::bid, 1001, 100, 50);
    book.add_order(now_ts(), BookSide::bid, 1002,  99, 40);
    book.add_order(now_ts(), BookSide::ask, 2001, 101, 60);
    book.add_order(now_ts(), BookSide::ask, 2002, 102, 70);

    book.print_order_book();

    // ========================================================
    // TEST 2: Aggressive crossing BUY
    // ========================================================
    std::cout << "\n[TEST 2] Aggressive BUY crosses ASK\n";

    book.add_order(now_ts(), BookSide::bid, 3001, 102, 80);
    book.print_order_book();

    // ========================================================
    // TEST 3: Exchange confirms trade
    // ========================================================
    std::cout << "\n[TEST 3] Exchange trade\n";

    book.on_trade(
        now_ts(),
        3001,
        2001,
        101,
        60
    );

    book.print_order_book();

    // ========================================================
    // TEST 4: Partial fill
    // ========================================================
    std::cout << "\n[TEST 4] Partial fill\n";

    book.add_order(now_ts(), BookSide::ask, 3002, 101, 200);
    book.add_order(now_ts(), BookSide::bid, 3003, 101, 50);

    book.print_order_book();

    // ========================================================
    // TEST 5: Amend order (price improvement)
    // ========================================================
    std::cout << "\n[TEST 5] Amend bid order\n";

    book.amend_order(
        now_ts(),
        BookSide::bid,
        1002,
        101,
        40
    );

    book.print_order_book();

    // ========================================================
    // TEST 6: Cancel best ask
    // ========================================================
    std::cout << "\n[TEST 6] Cancel best ASK\n";

    book.cancel_order(
        now_ts(),
        BookSide::ask,
        2002
    );

    book.print_order_book();

    // ========================================================
    // TEST 7: Deep crossing
    // ========================================================
    std::cout << "\n[TEST 7] Deep crossing BUY\n";

    book.add_order(now_ts(), BookSide::bid, 4001, 105, 500);
    book.print_order_book();

    // ========================================================
    // Final check
    // ========================================================
    std::cout << "\n[FINAL] Verify published book\n";
    book.verify_published_book();

    std::cout << "\n=== Simulation Complete ===\n";
    return 0;
}
