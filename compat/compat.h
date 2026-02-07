#pragma once

#include <cassert>
#include <cstdint>
#include <vector>
#include <list>
#include <map>
#include <unordered_map>
#include <queue>
#include <functional>
#include <iostream>
#include <algorithm>
#include <sstream>

/* =======================
   Macro replacements
   ======================= */

#define ZR_ASSERT(x) assert(x)
#define ZR_ASSERT_INFO(x, msg) assert(x)
#define ZR_ALWAYS_ASSERT(x) assert(x)
#define ZR_ALWAYS_ASSERT_INFO(x, msg) assert(x)
#define ZR_ABORT(msg) assert(false)
#define ZR_LIKELY(x) (x)
#define ZR_UNLIKELY(x) (x)

#define ZR_MDS_BEGIN namespace mds {
#define ZR_MDS_END }

#define ZR_CONCAT std::stringstream()

/* =======================
   Basic numeric types
   ======================= */

using Price = int64_t;
using Size = int64_t;
using Volume = int64_t;
using NumLevels = int32_t;
using ExchOrderID = int64_t;

/* =======================
   Enums
   ======================= */

enum class BookSide { bid, ask };
enum class AggressorSide { buy, sell, none };

enum class TickType {
    newOrderMsg,
    modOrderMsg,
    cancelOrderMsg,
    tradeMsg,
    newOrderCross,
    modOrderCross,
    iocOrderCross,
    mktOrderCross,
    cxlOrderCross,
    cxlOrderSelfTrade
};

/* =======================
   OrderInfo
   ======================= */

struct OrderInfo {
    ExchOrderID m_order_id{0};
    Price m_px{0};
    Size m_qty{0};
    BookSide m_side{BookSide::bid};

    OrderInfo() = default;
    OrderInfo(ExchOrderID id, Price px, Size qty, BookSide side)
        : m_order_id(id), m_px(px), m_qty(qty), m_side(side) {}

    ExchOrderID order_id() const { return m_order_id; }
    Price px() const { return m_px; }
    Size qty() const { return m_qty; }

    void fast_reset_to_null() {}
};

/* =======================
   GeneratedTrade
   ======================= */

struct GeneratedTrade {
    ExchOrderID m_buy_order_id{0};
    ExchOrderID m_sell_order_id{0};
    Price m_trd_price{0};
    Size m_trd_qty{0};
    AggressorSide m_aggressor{AggressorSide::none};
    TickType m_trd_reason{TickType::tradeMsg};
};

/* =======================
   Level
   ======================= */

struct Level {
    Price m_px{0};
    Size m_total_qty{0};
    Size m_uncrossed_qty{0};
    BookSide m_side{BookSide::bid};
    std::list<OrderInfo> m_order_list;

    Level() = default;
    Level(Price px, BookSide side) : m_px(px), m_side(side) {}

    Price px() const { return m_px; }
    Size qty() const { return m_total_qty; }
    Size uncrossed_qty() const { return m_uncrossed_qty; }
    int num_orders() const { return static_cast<int>(m_order_list.size()); }

    void add_order(OrderInfo& info, Size qty) {
        m_order_list.push_back(info);
        m_total_qty += qty;
        m_uncrossed_qty += qty;
    }

    void delete_order(OrderInfo&, Size qty) {
        m_total_qty -= qty;
        m_uncrossed_qty -= qty;
    }

    void reduce_order_qty(OrderInfo&, Size qty) {
        m_total_qty -= qty;
        m_uncrossed_qty -= qty;
    }

    void amend_order_qty(OrderInfo&, Size, Size delta) {
        m_total_qty += delta;
        m_uncrossed_qty += delta;
    }

    void move_order_to_last(OrderInfo&) {}
};

/* =======================
   Snapshots
   ======================= */

struct l1_snapshot {
    Price m_bid_px{0}, m_ask_px{0};
    Size m_bid_qty{0}, m_ask_qty{0};

    void reset() {
        m_bid_px = m_ask_px = 0;
        m_bid_qty = m_ask_qty = 0;
    }
};

struct lx_snapshot : l1_snapshot {
    int m_level_num{0};
};

/* =======================
   Published book helpers
   ======================= */

struct LevelBasic {
    Price m_px{0};
    Size m_qty{0};
    int m_num_orders{0};

    Price px() const { return m_px; }
    Size qty() const { return m_qty; }
    int num_orders() const { return m_num_orders; }

    void set_price(Price p) { m_px = p; }
    void set_qty(Size q) { m_qty = q; }
    void set_num_orders(int n) { m_num_orders = n; }
};

struct BasicOrderBookVec {
    using tiny_size_t = int;
    std::vector<LevelBasic> levels;

    BasicOrderBookVec() : levels(10) {}

    LevelBasic& operator[](tiny_size_t i) { return levels[i]; }
    const LevelBasic& operator[](tiny_size_t i) const { return levels[i]; }

    size_t size() const { return levels.size(); }

    void fast_emplace(int pos, Price px, Size qty, int n) {
        levels.insert(levels.begin() + pos, {px, qty, n});
        levels.pop_back();
    }

    void fast_erase(int pos) {
        levels.erase(levels.begin() + pos);
        levels.push_back({});
    }

    void fast_pop_front(int count) {
        levels.erase(levels.begin(), levels.begin() + count);
        while (levels.size() < 10)
            levels.push_back({});
    }
};

/* =======================
   OrderBook
   ======================= */

struct OrderBook {
    struct {
        BasicOrderBookVec m_bid_book;
        BasicOrderBookVec m_ask_book;
    } m_published_book;

    struct {
        TickType m_tick_type{TickType::tradeMsg};
        Price m_price{0};
        Size m_qty{0};
        BookSide m_side{BookSide::bid};
        bool m_is_exch_tick{false};
    } m_tick_info;

    int m_zanskar_id{0};

    void clear() {}
};

/* =======================
   Delegate (FIXED)
   ======================= */

// Minimal callable Delegate wrapper
template <typename Sig>
struct Delegate;

template <>
struct Delegate<void(void*)> {
    std::function<void(void*)> fn;

    Delegate() = default;
    Delegate(std::function<void(void*)> f) : fn(std::move(f)) {}

    void operator()() {
        if (fn)
            fn(nullptr);
    }

    void operator()(void* p) {
        if (fn)
            fn(p);
    }
};

template <>
struct Delegate<void()> {
    std::function<void()> fn;

    Delegate() = default;
    Delegate(std::function<void()> f) : fn(std::move(f)) {}

    void operator()() {
        if (fn)
            fn();
    }
};

/* =======================
   User-defined literal
   ======================= */

constexpr const char* operator"" _cs(const char* s, size_t) {
    return s;
}
struct TradeListener {
    static TradeListener& singleton() {
        static TradeListener t;
        return t;
    }

    void on_trade(ExchOrderID, ExchOrderID, Size, Price) {}
};
