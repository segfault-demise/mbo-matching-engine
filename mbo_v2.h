#ifndef ZR_MDS_OBB_MBO_V2_H
#define ZR_MDS_OBB_MBO_V2_H

// =======================
// Standard headers
// =======================
#include <cstddef>
#include <cstdint>
#include <functional>
#include <queue>
#include <vector>
#include <map>
#include <unordered_map>

// =======================
// Project headers
// =======================
#include "zr/ds/fixed_vector.h"
#include "zr/ds/enum_map.h"
#include "zr/ds/enum_util.h"
#include "zr/ds/mem_allocator.h"

#include "zr/meta/noncopyable.h"
#include "zr/meta/simple.h"

#include "zr/mds/mds_objects.h"
#include "zr/mds/base_market.h"
#include "zr/mds/exch/nse/msg_type.h"
#include "zr/mds/exch/nse/mkt_packet.h"
#include "zr/mds/exch/nse/defines.h"

#include "zr/refdata/base.h"
#include "zr/refdata/refdatahelper.h"

#include "zr/util/debug.h"
#include "zr/util/debug_helpers.h"
#include "zr/util/defines.h"
#include "zr/util/environment.h"
#include "zr/util/fn_util.h"
#include "zr/util/hash_map.h"
#include "zr/util/app_info.h"
#include "zr/util/latency_recorder.h"
#include "zr/util/logger.h"
#include "zr/util/timer.h"
#include "zr/util/utc_nanos.h"

// -----------------------
// FIX macro collision
// -----------------------
#ifdef ORDER_BOOK_SIZE
#undef ORDER_BOOK_SIZE
#endif

ZR_MDS_BEGIN

struct TickInfo;

namespace mbo_v2 {

constexpr int order_book_size() { return 10; }
static constexpr int ORDER_BOOK_SIZE = order_book_size();

// =======================
// Common aliases
// =======================
using LevelPtrVec = std::vector<Level*>;
using LevelPtrFixedVec = tiny_fixed_vector<Level*, ORDER_BOOK_SIZE>;
using book_size_t = BasicOrderBookVec::tiny_size_t;
using ListenerDelegate = Delegate<void()>;

// =======================
// Helpers
// =======================
inline bool is_our_order_id(ExchOrderID order_id) {
	return (order_id < 0);
}

// ============================================================================
// OrderBookVec
// ============================================================================
class OrderBookVec {
private:
	LevelPtrFixedVec m_levels;

public:
	BasicOrderBookVec* m_published_book{nullptr};
	int m_num_lvls_filled{0};
	int m_last_affected_level{ORDER_BOOK_SIZE};
	int m_last_pkt_affected_level{ORDER_BOOK_SIZE};
	int m_side_mult{0};
	BookSide m_side;
	Price m_price_lim{0};
	bool m_is_proxy{false};

	explicit OrderBookVec(BookSide side);

	void store_obptr(BasicOrderBookVec* order_book);

	int8_t get_num_lvls_filled() const;
	int8_t get_last_pkt_affected_lvl() const;
	int8_t get_last_affected_lvl() const;

	void set_last_pkt_affected_lvl(int n);
	void set_last_affected_lvl(int n);
	void reset_last_pkt_effect();

	Price getWorstPrice();
	Price getBestPrice();
	bool is_price_better(Price p1, Price p2);
	bool is_price_crossing(Price p1, Price p2);
	bool is_price_best(Price px);
	bool does_price_belong_to_top(Price px);

	Level* add_to_vec(Level& level);
	void remove_from_vec(Price px);
	void add_at_last(Level* level);

	Level* get_top_level();
	const Level* get_level(book_size_t i) const;

	Volume try_crossing(
		Price px,
		Size& qty,
		ExchOrderID order_id,
		LevelPtrVec& crossed_buffer,
		std::queue<GeneratedTrade>& generated_trades,
		TickType tick_type
	);

	void update_published_book(Level& lvl);
	void undo_top_level_crossing();
	void write_book(lx_snapshot* snaps, NumLevels num_levels);
	void clear();
	void print_book();
	void verify_published_book();
};

// ============================================================================
// HalfBookMBO
// ============================================================================
using orders_set_t = std::unordered_map<
	ExchOrderID,
	Size,
	std::hash<ExchOrderID>,
	std::equal_to<ExchOrderID>,
	SingleObjectAllocator<std::pair<const ExchOrderID, Size>>
>;

class HalfBookMBO : noncopyable {
public:
	using level_map_t =
		std::map<Price,
				 Level*,
				 std::less<Price>,
				 SingleObjectAllocator<std::pair<const Price, Level*>>>;

	using level_unord_it_t =
		std::unordered_map<
			Price,
			Level,
			std::hash<Price>,
			std::equal_to<Price>,
			SingleObjectAllocator<std::pair<const Price, Level>>
		>::iterator;

public:
	explicit HalfBookMBO(BookSide side);

	void init(
		BasicOrderBookVec* order_book,
		TickInfo* tick_info,
		ListenerDelegate* listener_ptr
	);

	void clear();

	// queries
	const OrderInfo& get_order(ExchOrderID order_id) const;
	OrderInfo* get_order_ptr(ExchOrderID order_id);

	bool is_order_filled(ExchOrderID orderID);

	const Level* get_level(book_size_t i) const;

	int8_t get_top_filled_lvls() const;
	int8_t get_last_affected_lvl() const;

	// book ops
	void print_order_book();
	void verify_published_book();
	void reset_last_pkt_effect();

	void write_l1_snapshot(l1_snapshot& snapshot);
	void write_snapshots(lx_snapshot* snaps, NumLevels num_levels);
	void write_snapshots(std::vector<lx_snapshot>& snaps, NumLevels num_levels);

	void reduce_uncrossed_qty(Price px, Size trade_qty);

	void handle_crossing_on_add(
		Price px,
		Size& qty,
		ExchOrderID order_id,
		std::queue<GeneratedTrade>& generated_trades,
		TickInfo& tick_info
	);

	Volume try_crossing_on_bottom_levels(
		Price px,
		Size& qty,
		ExchOrderID order_id,
		std::queue<GeneratedTrade>& generated_trades,
		TickType tick_type
	);

	void clear_crossed_buffer();

	// order ops
	void add_order(
		ExchOrderID order_id,
		Price px,
		Size qty,
		Size qty_remaining
	);

	void amend_order(
		ExchOrderID order_id,
		Price px,
		Size qty,
		Size qty_remaining,
		Price& old_px,
		Size& old_qty,
		int8_t& old_level
	);

	void cancel_order(
		ExchOrderID order_id,
		TickInfo& tick_info
	);

	void reduce_order_qty(
		OrderInfo& order_info,
		[[maybe_unused]] Price px,
		Size qty
	);

	bool try_fill_order(
		ExchOrderID order_id,
		[[maybe_unused]] Price px,
		Size qty
	);

	// proxy-only
	void generate_trades_for_proxy(
		std::queue<GeneratedTrade>& generated_trades,
		ExchOrderID order_id
	);

private:
	Price M_side_px(Price raw_px) const;

	void add_to_rem_lvls_map(Level* level);
	void remove_from_rem_lvls_map(Price px);

	bool move_from_map_to_vec();
	void delete_from_buffer(Price px);

	void add_level_to_required_partition(Level& level);
	void try_create_new_level(OrderInfo& order_info, Size qty_remaining);

	int8_t delete_level(Price px);
	int8_t delete_order_from_level(
		OrderInfo& order_info,
		Level& level,
		Size uncrossed_qty
	);

	void move_order_to_last(
		OrderInfo& order_info,
		Level& level
	);

private:
	using order_map_t =
		std::unordered_map<
			ExchOrderID,
			OrderInfo,
			std::hash<ExchOrderID>,
			std::equal_to<ExchOrderID>,
			SingleObjectAllocator<std::pair<const ExchOrderID, OrderInfo>>
		>;

	class LevelContext {
		HalfBookMBO& m_parent;
		Price m_raw_px;
		bool m_is_new_level{false};
		level_unord_it_t m_level_it;
		Level* m_level{nullptr};

	public:
		explicit LevelContext(
			HalfBookMBO& parent,
			Price raw_px,
			bool allow_new
		);

		~LevelContext();

		bool is_level_created_now() const;
		Level& level();
		Price px() const;

	private:
		level_unord_it_t M_level_it(
			Price raw_px,
			bool allow_new
		);
	};

private:
	BookSide m_side;

	order_map_t m_order_info;
	level_map_t m_rem_lvls_info;

	std::unordered_map<
		Price,
		Level,
		std::hash<Price>,
		std::equal_to<Price>,
		SingleObjectAllocator<std::pair<const Price, Level>>
	> m_all_lvls_info;

	OrderBookVec m_top_levels;
	LevelPtrVec m_crossed_buffer;

	TickInfo* m_tick_info{nullptr};
	ListenerDelegate* m_listener{nullptr};

	const Price m_size_mult;
	const bool m_is_proxy;
};

// ============================================================================
// HalfBooksMap - fixed bid/ask container (HalfBookMBO is non-copyable and
// not default-constructible, so std::map cannot be used)
// ============================================================================
struct HalfBooksMap {
	HalfBookMBO m_bid{BookSide::bid};
	HalfBookMBO m_ask{BookSide::ask};

	HalfBookMBO& operator[](BookSide side) {
		return side == BookSide::bid ? m_bid : m_ask;
	}
	const HalfBookMBO& operator[](BookSide side) const {
		return side == BookSide::bid ? m_bid : m_ask;
	}
};

// ============================================================================
// BookMBO
// ============================================================================
class BookMBO : noncopyable {
	using book_side_helper_t = EnumHelper<BookSide>;

public:
	using ExchInstrumentInfo = refdata::InstrumentInfo;

	explicit BookMBO(
		const ExchInstrumentInfo& exch_instrument_info,
		ListenerDelegate listener
	);

	~BookMBO() = default;

	// interface
	void print_order_book();
	void verify_published_book();
	void clear();

	const OrderBook& get_order_book_ref() const;
	const Level* get_level(BookSide side, book_size_t i) const;

	utc_nanos_t get_exchange_timestamp() const;
	bool book_in_cross_state() const;

	// packet handlers
	void initialise_tick_info_object(
		const exch::nse::MktDataPacket& packet
	);

	void add_order(
		utc_nanos_t time_stamp,
		BookSide side,
		ExchOrderID order_id,
		Price px,
		Size qty
	);

	void amend_order(
		utc_nanos_t time_stamp,
		BookSide side,
		ExchOrderID order_id,
		Price px,
		Size qty
	);

	void cancel_order(
		utc_nanos_t time_stamp,
		BookSide side,
		ExchOrderID order_id
	);

	void on_trade(
		utc_nanos_t time_stamp,
		ExchOrderID buy_order_id,
		ExchOrderID sell_order_id,
		Price trade_px,
		Size trade_qty
	);

	// snapshots
	void write_l1_snapshot(l1_snapshot& snapshot);
	void write_lx_snapshot(lx_snapshot* snaps, NumLevels num_levels);
	void write_lx_snapshot(std::vector<lx_snapshot>& snaps, NumLevels num_levels);

	// proxy helpers
	void generate_proxy_trade(GeneratedTrade trade);

	void clear_trades_from_list();
	void clear_trade_from_list(
		ExchOrderID buy_order_id,
		ExchOrderID sell_order_id,
		Price trd_px = 0
	);
	void clear_unrelated_trades(
		ExchOrderID buy_order_id,
		ExchOrderID sell_order_id
	);

private:
	void reset_last_pkt_effect();

	void set_last_trade_tick_info(
		const exch::nse::MktDataPacket& packet
	);

	void set_levels_filled_info();
	void reset_levels_filled_info();

	Size handle_crossing_on_add(
		Price px,
		Size qty,
		BookSide side,
		ExchOrderID order_id,
		TickInfo& tick_info
	);

	void try_crossing_for_order(
		ExchOrderID order_id,
		BookSide side,
		TickInfo& tick_info
	);

	AggressorSide validate_generated_trades(
		OrderInfo* buy_order_info,
		OrderInfo* sell_order_info,
		Price trd_px,
		Size trd_qty
	);

	void apply_cancel_on_generated_trades(
		ExchOrderID& aggressor_id,
		TickType& aggressor_trade_reason
	);

	void send_aggressor_cb();
	void send_listener_cb();

	void handle_market_order(utc_nanos_t time_stamp, BookSide side, ExchOrderID order_id, Size qty);
	void handle_ioc_order(utc_nanos_t time_stamp, BookSide side, ExchOrderID order_id, Price px, Size& qty);
	bool does_order_id_exist(ExchOrderID orderID, Size trade_qty);

private:
	HalfBooksMap m_half_books;
	ExchInstrumentInfo m_exch_instrument_info;
	exch::nse::MktDataPacket m_lastTickInfo;
	utc_nanos_t m_last_time_stamp_exch{};

	orders_set_t m_all_orders;
	AggressorSide m_aggressive_order_side{AggressorSide::none};
	exch::nse::OrderType m_trade_aggressor{exch::nse::OrderType::NONE};

	ExchOrderID m_last_seen_order_id{0};
	ExchOrderID m_curr_order_id{0};

	bool m_is_crossed{false};
	std::queue<GeneratedTrade> m_generated_trades;

	OrderBook m_l2_book;
	TickInfo m_ticks_buffer[2];
	TickInfo m_aggressor_tick;

	Price m_last_trd_price{0};
	Size m_last_trd_qty{0};

	ListenerDelegate m_listener;
	const bool m_is_proxy;

	const bool send_proxy_trade_ticks =
		s_app_info.env_map().find_value<bool>(
			"send_proxy_trade_ticks", false
		);

	bool m_apply_crossing{false};
	bool m_send_aggressor_tick{false};
	int64_t m_session_start_time_int{0};
};

} // namespace mbo_v2

ZR_MDS_END

#endif
