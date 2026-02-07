#pragma once
#include "../../compat/compat.h"
#include "../util/base_defines.h"

#ifdef ORDER_BOOK_SIZE
#undef ORDER_BOOK_SIZE
#endif
#define ORDER_BOOK_SIZE 10

ZR_MDS_BEGIN

// ---------------- TickInfo ----------------
struct TickInfo {
	TickType m_tick_type{};
	Price m_price{0};
	Size m_qty{0};
	BookSide m_side{BookSide::bid};
	// int8_t m_bid_effected_lvl{};
	//  int8_t m_ask_effected_lvl{};

	uint64_t m_exanic_time{};
	uint64_t m_exch_time{};
	uint64_t m_recv_time{};

	Price m_ltp{};
	Size m_ltq{};

	struct TradeInfo {
		ExchOrderID m_buy_order_id{0};
		ExchOrderID m_sell_order_id{0};
	};

	struct ImpTradeInfo {
		Size m_qty{0};
		Price m_price{0};
		ExchOrderID m_aggressor_order_id{0};
	};

	struct CancelInfo {
		ExchOrderID m_order_id{0};
		ExchOrderID m_aggressor_id{0};
	};

	struct ModInfo {
		Price old_px;
		Size old_qty;
		ExchOrderID order_id;
	};
	
	union Info {
		TradeInfo m_trade_info;
		ImpTradeInfo m_imp_trade_info;
		CancelInfo m_cxl_info;
		ModInfo m_mod_info;
		Info() {}
	} m_Info;
	
	bool m_is_exch_tick{false};
	int8_t m_bid_filled_lvls{0};
	int8_t m_ask_filled_lvls{0};
	
	int8_t m_bid_effected_lvl{0};
	int8_t m_ask_effected_lvl{0};
	


	void reset() {}
	void copy(const TickInfo&) {}
	void create_new_tick(ExchOrderID, Price, Size, BookSide) {}
	void create_mod_without_info(Price, Size, BookSide) {}
	void change_mod_to_cancel(const TickInfo&) {}
};

// ---------------- BasicOrderBookVec ----------------
struct BasicOrderBookVec {
	using tiny_size_t = int;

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

	LevelBasic m_levels[ORDER_BOOK_SIZE]{};

	LevelBasic& operator[](tiny_size_t i) { return m_levels[i]; }
	const LevelBasic& operator[](tiny_size_t i) const { return m_levels[i]; }

	void fast_emplace(tiny_size_t, Price, Size, int) {}
	void fast_erase(tiny_size_t) {}
	void fast_pop_front(tiny_size_t) {}
	size_t size() const { return ORDER_BOOK_SIZE; }
};

// ---------------- OrderBook ----------------
struct PublishedBook {
	BasicOrderBookVec m_bid_book;
	BasicOrderBookVec m_ask_book;
};

struct OrderBook {
	PublishedBook m_published_book;
	TickInfo m_tick_info;
	int m_zanskar_id{0};

	void clear() {}
};

ZR_MDS_END
