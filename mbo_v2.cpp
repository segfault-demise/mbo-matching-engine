#include "zr/util/base_defines.h"
#include "mbo_v2.h"
#include "zr/mds/base_market.h"
#include "zr/mds/exch/nse/mkt_packet.h"
#include "zr/mds/mds_objects.h"
#include "zr/util/defines.h"
#include "zr/util/latency_recorder.h"

ZR_MDS_BEGIN

namespace mbo_v2 {

//
// OrderBookVec
//

OrderBookVec::OrderBookVec(BookSide side)
	: m_side(side),
	  m_side_mult((side == BookSide::bid) ? -1 : 1),
	  m_price_lim((side == BookSide::bid) ? 0 : INT64_MAX - 2),
	  m_is_proxy(s_app_info.use_proxy_exch_sim()) {
	for (book_size_t i = 0; i < ORDER_BOOK_SIZE; i++) {
		m_levels.push_back(nullptr);
	}
}

void OrderBookVec::store_obptr(BasicOrderBookVec* order_book) {
	m_published_book = order_book;
}

int8_t OrderBookVec::get_num_lvls_filled() const {
	return static_cast<int8_t>(m_num_lvls_filled);
}

int8_t OrderBookVec::get_last_pkt_affected_lvl() const {
	return static_cast<int8_t>(m_last_pkt_affected_level);
}

int8_t OrderBookVec::get_last_affected_lvl() const {
	return static_cast<int8_t>(m_last_affected_level);
}

void OrderBookVec::set_last_pkt_affected_lvl(int n) {
	m_last_pkt_affected_level = n;
}

void OrderBookVec::set_last_affected_lvl(int n) {
	m_last_affected_level = n;
}

void OrderBookVec::reset_last_pkt_effect() {
	m_last_pkt_affected_level = ORDER_BOOK_SIZE;
}

Price OrderBookVec::getWorstPrice() {
	ZR_ASSERT_INFO((m_num_lvls_filled > 0), "Cannot ask for price level in empty book");
	return m_levels[static_cast<book_size_t>(m_num_lvls_filled - 1)]->px();
}

Price OrderBookVec::getBestPrice() {
	ZR_ASSERT_INFO((m_num_lvls_filled > 0), "Cannot ask for price level in empty book");
	return m_levels[0]->px();
}

bool OrderBookVec::is_price_better(Price p1, Price p) {
	return (p1 * m_side_mult <= p * m_side_mult);
}

bool OrderBookVec::is_price_crossing(Price p1, Price p) {
	return (p1 * m_side_mult >= p * m_side_mult);
}

bool OrderBookVec::is_price_best(Price px) {
	if (m_num_lvls_filled == 0) {
		return true;
	}
	return (px * m_side_mult < m_levels[0]->px() * m_side_mult);
}

bool OrderBookVec::does_price_belong_to_top(Price px) {
	if (m_num_lvls_filled < ORDER_BOOK_SIZE) {
		return true;
	}
	return is_price_better(px, getWorstPrice());
}

//just check where to insert the vector and insert it there using memmove. also check if the current level is nullptr, if that is the case then just do map[pos]=level
// note that this will be the case only when the vector is not filled
Level* OrderBookVec::add_to_vec(Level& level) {
	int pos = m_num_lvls_filled;
	ZR_ASSERT_INFO((level.m_side == m_side), ZR_CONCAT << "Level side is not same as ours " << level);
	if (m_num_lvls_filled == 0) {
		pos = 0;
	} else if (is_price_better(getWorstPrice(), level.px())) {
		pos = m_num_lvls_filled;
	} else {
		int low = 0, high = m_num_lvls_filled - 1;
		int mid;
		while (low <= high) {
			mid = (low + high) / 2;
			// get pos from here
			ZR_ASSERT_INFO(m_levels[mid]->px() == (*m_published_book)[mid].px(),
						   ZR_CONCAT << "Levels and book shd match but not " << (*(m_levels[mid])) << " "
									 << (*m_published_book)[mid]);
			if (is_price_better(level.px(), (*m_published_book)[static_cast<book_size_t>(mid)].px())) {
				pos = mid;
				high = mid - 1;
			} else {
				low = mid + 1;
			}
		}
		ZR_ASSERT_INFO((pos <= m_num_lvls_filled - 1),
					   ZR_CONCAT << "Need to get a pos if binary search done " << pos << " " << m_num_lvls_filled);
	}
	Level* curr_lvl = m_levels[pos];
	if (curr_lvl == nullptr) {
		m_levels[pos] = &level;
		auto idx = static_cast<book_size_t>(pos);
		(*m_published_book)[idx].set_price(level.px());
		(*m_published_book)[idx].set_qty(level.uncrossed_qty());
		(*m_published_book)[idx].set_num_orders(level.num_orders());
		m_num_lvls_filled++;
		m_last_affected_level = pos;
		m_last_pkt_affected_level = std::min(pos, m_last_pkt_affected_level);
		return nullptr;
	} else {
		Level* last_lvl = m_levels[ORDER_BOOK_SIZE - 1];
		m_levels.fast_insert(static_cast<book_size_t>(pos), &level);
		m_num_lvls_filled++;
		m_last_affected_level = pos;
		m_last_pkt_affected_level = std::min(pos, m_last_pkt_affected_level);
		(*m_published_book)
			.fast_emplace(static_cast<book_size_t>(pos), level.px(), level.uncrossed_qty(), level.num_orders());
		ZR_ASSERT_INFO((*m_published_book).size() == ORDER_BOOK_SIZE,
					   ZR_CONCAT << "Expect size to be " << ORDER_BOOK_SIZE << " but " << (*m_published_book).size());
		if (m_num_lvls_filled > ORDER_BOOK_SIZE) {
			m_num_lvls_filled = ORDER_BOOK_SIZE;
		}
		return last_lvl;
	}
	ZR_ABORT(ZR_CONCAT << "shdn't reach here " << (level));
	return nullptr;
}


// find the level corresponding to the price and then remove it. make sure to update the published orderbook
void OrderBookVec::remove_from_vec(Price px) {
	int low = 0, high = m_num_lvls_filled - 1;
	int mid;
	while (low <= high) {
		mid = (low + high) / 2;
		Level* lvl = m_levels[mid];
		if (lvl->px() == px) {
			(*m_published_book).fast_erase(static_cast<book_size_t>(mid));
			ZR_ASSERT_INFO((*m_published_book).size() == ORDER_BOOK_SIZE,
						   ZR_CONCAT << "Expect size to be " << ORDER_BOOK_SIZE << " but "
									 << (*m_published_book).size());
			m_last_affected_level = mid;
			m_last_pkt_affected_level = std::min(mid, m_last_pkt_affected_level);
			m_levels.fast_erase(static_cast<book_size_t>(mid));
			m_num_lvls_filled--;
			ZR_ASSERT_INFO(m_levels[m_num_lvls_filled] == nullptr,
						   ZR_CONCAT << "Expected null but found " << (&m_levels[m_num_lvls_filled]));
			ZR_ASSERT_INFO(m_levels[ORDER_BOOK_SIZE - 1] == nullptr,
						   ZR_CONCAT << "Expected null at last level but found " << (&m_levels[ORDER_BOOK_SIZE - 1]));
			return;
		} else if (is_price_better(px, lvl->px())) {
			high = mid - 1;
		} else {
			low = mid + 1;
		}
	}
	ZR_ABORT(ZR_CONCAT << "Level shd be found in vector " << px);
}



// simply add a level in the end of the vector list
void OrderBookVec::add_at_last(Level* level) {
	ZR_ASSERT_INFO((level->m_side == m_side), ZR_CONCAT << "Level side is not same as ours " << (*level));
	m_levels[m_num_lvls_filled] = level;
	auto idx = static_cast<book_size_t>(m_num_lvls_filled);
	(*m_published_book)[idx].set_price(level->px());
	(*m_published_book)[idx].set_qty(level->uncrossed_qty());
	(*m_published_book)[idx].set_num_orders(level->num_orders());
	m_num_lvls_filled++;
}

//simple
Level* OrderBookVec::get_top_level() {
	return m_levels[0];
}

//simple
const Level* OrderBookVec::get_level(book_size_t i) const {
	return m_levels[i];
}


//do crossing. Check for the adjusted price and check if there is crossing, if that happens, adjust the quantities accordingly ( by quantity I mean till the current bid price is greater than the ask, adjust the uncrossed quantity), of course this will lead to the deletion of multiple levels. Also, add the trades in the generated trades queue
Volume OrderBookVec::try_crossing(Price px,
								  Size& qty,
								  ExchOrderID order_id,
								  LevelPtrVec& crossed_buffer,
								  std::queue<GeneratedTrade>& generated_trades,
								  TickType tick_type) {
	int pos = 0;
	int shift_offset = 0;
	Volume trade_volume = 0;
	for (; pos < m_num_lvls_filled; pos++) {
		Level* curr_lvl = m_levels[pos];
		if (curr_lvl == nullptr) {
			shift_offset = m_num_lvls_filled;
			break;
		}

		if (is_price_crossing(px, curr_lvl->px())) {
			m_last_affected_level = 0;
			m_last_pkt_affected_level = 0;
			auto it = (curr_lvl->m_order_list).begin();
			while (it != (curr_lvl->m_order_list).end()) {
				Size trd_qty = std::min(qty, it->qty());
				if (m_side == BookSide::bid) {
					generated_trades.push(
						{it->order_id(), order_id, curr_lvl->px(), trd_qty, AggressorSide::sell, tick_type});
				} else {
					generated_trades.push(
						{order_id, it->order_id(), curr_lvl->px(), trd_qty, AggressorSide::buy, tick_type});
				}
				trade_volume += (curr_lvl->px()) * (trd_qty);
				qty -= trd_qty;
				curr_lvl->m_uncrossed_qty -= trd_qty;
				if (qty == 0) {
					if (curr_lvl->m_uncrossed_qty == 0) {
						shift_offset = pos + 1;
						break;
					}
					(*m_published_book)[static_cast<book_size_t>(pos)].set_qty(curr_lvl->m_uncrossed_qty);
					shift_offset = pos;
					break;
				}
				++it;
			}
			if (curr_lvl->m_uncrossed_qty == 0) {
				shift_offset = pos + 1;
				crossed_buffer.push_back(curr_lvl);
			}
		} else {
			shift_offset = pos;
			break;
		}

		if (qty == 0) {
			break;
		}
	}
	if (shift_offset > 0) {
		m_levels.fast_pop_front(static_cast<book_size_t>(shift_offset));
		(*m_published_book).fast_pop_front(static_cast<book_size_t>(shift_offset));
		ZR_ASSERT_INFO((*m_published_book).size() == ORDER_BOOK_SIZE,
					   ZR_CONCAT << "Expect size to be " << ORDER_BOOK_SIZE << " but " << (*m_published_book).size());
		m_num_lvls_filled -= shift_offset;
	}
	return trade_volume;
}



// basically check if the level can be inserted (if it is insertable, it should be already there and update the orderinfo values)
// check if the highest level is not much better than the current level
void OrderBookVec::update_published_book(Level& lvl) {
	int end = m_num_lvls_filled;
	if (end == 0) {
		return;
	}
	m_last_affected_level = ORDER_BOOK_SIZE;
	if (!is_price_better(lvl.px(), (*m_published_book)[static_cast<book_size_t>(end - 1)].px())) {
		return;
	}
	if (!is_price_better((*m_published_book)[0].px(), lvl.px())) {
		m_last_affected_level = 0;
		m_last_pkt_affected_level = 0;
		return;
	}
	int start = 0;
	int mid;
	while (start <= end) {
		mid = (start + end) / 2;
		BasicOrderBookVec::LevelBasic& curr_lvl = (*m_published_book)[static_cast<book_size_t>(mid)];
		if (curr_lvl.px() == lvl.px()) {
			curr_lvl.set_qty(lvl.uncrossed_qty());
			curr_lvl.set_num_orders(lvl.num_orders());
			m_last_affected_level = mid;
			m_last_pkt_affected_level = std::min(mid, m_last_pkt_affected_level);
			return;
		} else if (is_price_better(lvl.px(), curr_lvl.px())) {
			end = mid - 1;
		} else {
			start = mid + 1;
		}
	}
}


// reset level 0
void OrderBookVec::undo_top_level_crossing() {
	if (m_num_lvls_filled > 0) {
		m_levels[0]->m_uncrossed_qty = m_levels[0]->qty();
		(*m_published_book)[0].set_qty(m_levels[0]->m_uncrossed_qty);
		m_last_affected_level = 0;
		m_last_pkt_affected_level = 0;
	}
}



// write in the snaps, till certain level of the orderbook
void OrderBookVec::write_book(lx_snapshot* snaps, NumLevels num_levels) {
	int lvls_to_fill = std::min(static_cast<int>(num_levels), m_num_lvls_filled);
	if (m_side == BookSide::bid) {
		for (int i = 0; i < lvls_to_fill; i++) {
			snaps[i].m_bid_px = m_levels[i]->px();
			snaps[i].m_bid_qty = m_levels[i]->qty();
		}
	} else {
		for (int i = 0; i < lvls_to_fill; i++) {
			snaps[i].m_ask_px = m_levels[i]->px();
			snaps[i].m_ask_qty = m_levels[i]->qty();
		}
	}
}

void OrderBookVec::clear() {
	m_levels.clear();
	for (book_size_t i = 0; i < ORDER_BOOK_SIZE; i++) {
		m_levels.push_back(nullptr);
	}
	m_num_lvls_filled = 0;
	m_last_affected_level = ORDER_BOOK_SIZE;
	m_last_pkt_affected_level = ORDER_BOOK_SIZE;
}

void OrderBookVec::print_book() {
	if (m_num_lvls_filled == ORDER_BOOK_SIZE) {
		for (int i = 0; i < m_num_lvls_filled; i++) {
			std::cout << m_levels[i]->px() << " " << m_levels[i]->uncrossed_qty() << " " << m_levels[i]->num_orders()
					  << "  ";
		}
		std::cout << '\n';
	}
}


// check if orderbookvec and mpublishedbook are the same or not (same for min size and same for common fields)
void OrderBookVec::verify_published_book() {
	book_size_t i = 0;
	book_size_t end = static_cast<book_size_t>(m_num_lvls_filled);
	while (i < end) {
		bool flag = ((*m_published_book)[i].qty() == m_levels[i]->uncrossed_qty());
		flag = flag && ((*m_published_book)[i].px() == m_levels[i]->px());
		flag = flag && ((*m_published_book)[i].num_orders() == m_levels[i]->num_orders());
		ZR_ALWAYS_ASSERT_INFO(flag,
							  ZR_CONCAT << "Book and published are not matching " << (*m_levels[i]) << " "
										<< (*m_published_book)[i]);
		i++;
	}
	while (i < ORDER_BOOK_SIZE) {
		bool flag = ((*m_published_book)[i].qty() == 0);
		flag = flag && ((*m_published_book)[i].px() == 0);
		flag = flag && ((*m_published_book)[i].num_orders() == 0);
		ZR_ALWAYS_ASSERT_INFO(flag,
							  ZR_CONCAT << "Published book have non zero empty levels " << (*m_published_book)[i]);
		flag = (m_levels[i] == nullptr);
		ZR_ALWAYS_ASSERT_INFO(flag, ZR_CONCAT << "m_levels book have non zero empty levels " << *(m_levels[i]));
		i++;
	}
}

//
// HalfBookMBO
//
void BookMBO::print_order_book() {
	std::cout << "\n===== ORDER BOOK =====\n";
	std::cout << "----- BIDS -----\n";
	m_half_books[BookSide::bid].print_order_book();

	std::cout << "----- ASKS -----\n";
	m_half_books[BookSide::ask].print_order_book();

	std::cout << "======================\n";
}

HalfBookMBO::HalfBookMBO(BookSide side)
	: m_side(side),
	  m_top_levels(side),
	  m_size_mult((side == BookSide::bid) ? -1 : 1),
	  m_is_proxy(s_app_info.use_proxy_exch_sim()) {}

void HalfBookMBO::init(
	BasicOrderBookVec* order_book,
	TickInfo* tick_info,
	ListenerDelegate* listener_ptr
) {
	m_top_levels.store_obptr(order_book);
	m_tick_info = tick_info;
	m_listener = listener_ptr;
}

Price HalfBookMBO::M_side_px(Price raw_px) const {
	return raw_px * m_size_mult;
}

void HalfBookMBO::remove_from_rem_lvls_map(Price px) {
	m_rem_lvls_info.erase(M_side_px(px));
}

HalfBookMBO::LevelContext::LevelContext(
	HalfBookMBO& parent,
	Price raw_px,
	bool allow_new
)
	: m_parent(parent), m_raw_px(raw_px) {
	m_level_it = M_level_it(raw_px, allow_new);
	m_level = (m_level_it != m_parent.m_all_lvls_info.end()) ? &(m_level_it->second) : nullptr;
}

HalfBookMBO::LevelContext::~LevelContext() {
	if (m_level != nullptr && m_level_it != m_parent.m_all_lvls_info.end()) {
		if (m_level->qty() == 0) {
			m_parent.m_all_lvls_info.erase(m_level_it);
		}
	}
}

bool HalfBookMBO::LevelContext::is_level_created_now() const {
	return m_is_new_level;
}

Level& HalfBookMBO::LevelContext::level() {
	ZR_ASSERT(m_level != nullptr);
	return *m_level;
}

Price HalfBookMBO::LevelContext::px() const {
	return m_raw_px;
}

HalfBookMBO::level_unord_it_t HalfBookMBO::LevelContext::M_level_it(Price raw_px, bool allow_new) {
	Price key = m_parent.M_side_px(raw_px);
	auto it = m_parent.m_all_lvls_info.find(key);
	if (it != m_parent.m_all_lvls_info.end()) {
		return it;
	}
	if (!allow_new) {
		ZR_ABORT(ZR_CONCAT << "Level not found for px " << raw_px);
	}
	m_parent.m_all_lvls_info.emplace(key, Level(raw_px, m_parent.m_side));
	level_unord_it_t new_it = m_parent.m_all_lvls_info.find(key);
	m_is_new_level = true;
	return new_it;
}

void HalfBookMBO::move_order_to_last(OrderInfo& order_info, Level& level) {
	(void)order_info;
	(void)level;
}

void HalfBookMBO::clear() {
	m_order_info.clear();
	m_rem_lvls_info.clear();
	m_all_lvls_info.clear();
	m_crossed_buffer.clear();
	m_top_levels.clear();
}

const OrderInfo& HalfBookMBO::get_order(ExchOrderID order_id) const {
	auto it = m_order_info.find(order_id);
	ZR_ASSERT(it != m_order_info.end());
	return it->second;
}

OrderInfo* HalfBookMBO::get_order_ptr(ExchOrderID order_id) {
	auto it = m_order_info.find(order_id);
	return (it != m_order_info.end()) ? &meta::remove_const(it->second) : nullptr;
}

const Level* HalfBookMBO::get_level(book_size_t i) const {
	return m_top_levels.get_level(i);
}

int8_t HalfBookMBO::get_top_filled_lvls() const {
	return m_top_levels.get_num_lvls_filled();
}

int8_t HalfBookMBO::get_last_affected_lvl() const {
	return m_top_levels.get_last_affected_lvl();
}

void HalfBookMBO::print_order_book() {
	m_top_levels.print_book();
}

void HalfBookMBO::verify_published_book() {
	m_top_levels.verify_published_book();
}

// add current level to the removed levels map
void HalfBookMBO::add_to_rem_lvls_map(Level* level) {
	(void)level;
	if (level == nullptr) {
		return;
	}
	m_rem_lvls_info.try_emplace(this->M_side_px(level->px()), level);

}

// moving fron the removed map to the vector (because some entry might have been deleted) Remove the best element from the map and insert it in the vec
bool HalfBookMBO::move_from_map_to_vec() {
	auto next_best_lvl_it = m_rem_lvls_info.begin();
	if (next_best_lvl_it == m_rem_lvls_info.end()) {
		return false;
	}
	m_top_levels.add_at_last(next_best_lvl_it->second);
	m_rem_lvls_info.erase(next_best_lvl_it);
	return true;
}


// delete from the crossed buffer
void HalfBookMBO::delete_from_buffer(Price px) {
	for (auto lvl_it = m_crossed_buffer.begin(); lvl_it != m_crossed_buffer.end(); lvl_it++) {
		if ((*lvl_it)->px() == px) {
			m_crossed_buffer.erase(lvl_it);
			break;
		}
	}
}


// decide whether to add the level either to the vector or the removed map
void HalfBookMBO::add_level_to_required_partition(Level& level) {
	if (m_top_levels.does_price_belong_to_top(level.px())) {
		Level* removed_lvl = m_top_levels.add_to_vec(level);
		add_to_rem_lvls_map(removed_lvl);
	} else {
		add_to_rem_lvls_map(&level);
	}
}


// check if a new level can be created or not. If it is possible to create, then check where exactly to add
void HalfBookMBO::try_create_new_level(OrderInfo& order_info, Size qty_remaining) {
	LevelContext lvl_ctx{*this, order_info.px(), true};
	Level& l_lvl = lvl_ctx.level();
	l_lvl.add_order(order_info, qty_remaining);
	if (lvl_ctx.is_level_created_now()) {
		if (l_lvl.m_uncrossed_qty == 0) {
			m_crossed_buffer.push_back(&l_lvl);
		} else {
			add_level_to_required_partition(lvl_ctx.level());
		}
	} else {
		m_top_levels.update_published_book(l_lvl);
	}
}


// simple deletion (but you have to adjust the vector accordingly) check if the level being deleted is the best or the worst. In either of the cases remove

// Doubt
int8_t HalfBookMBO::delete_level(Price px) {
	if (m_top_levels.is_price_best(px)) {
		delete_from_buffer(px);
		m_top_levels.set_last_pkt_affected_lvl(0);
		m_top_levels.set_last_affected_lvl(0);
		return 0;
	} else if (m_top_levels.is_price_better(px, m_top_levels.getWorstPrice())) {
		m_top_levels.remove_from_vec(px);
		move_from_map_to_vec();
		return m_top_levels.get_last_affected_lvl();
	} else {
		remove_from_rem_lvls_map(px);
		return ORDER_BOOK_SIZE;
	}
}


// delete an order from a level, check if the quantity has become zero, in which case you should remove the entire level, otherwise, just update the level
int8_t HalfBookMBO::delete_order_from_level(OrderInfo& order_info, Level& level, Size uncrossed_qty) {
	level.delete_order(order_info, uncrossed_qty);
	if (level.qty() == 0) {
		return delete_level(order_info.px());
	} else {
		m_top_levels.update_published_book(level);
		return m_top_levels.get_last_affected_lvl();
	}
}

// reduce uncrossed quatity by trade_qty, find the price, make the trade, check if the current value has become zero. If yes then check if it is empty, if it is, then remove from the vector/ m_rem_levels_info. Finally update the level, if the quantity is not zero
void HalfBookMBO::reduce_uncrossed_qty(Price px, Size trade_qty) {
	auto lvl_it = m_all_lvls_info.find(px);
	if (lvl_it != m_all_lvls_info.end()) {
		Level& lvl = (lvl_it->second);
		lvl.m_uncrossed_qty -= trade_qty;
		if (lvl.m_uncrossed_qty == 0) {
			m_crossed_buffer.push_back(&lvl);
			if (m_top_levels.is_price_better(px, m_top_levels.getWorstPrice())) {
				m_top_levels.remove_from_vec(px);
				move_from_map_to_vec();
			} else {
				remove_from_rem_lvls_map(px);
			}
		} else {
			m_top_levels.update_published_book(lvl);
		}
	}
}


// add a price/quantity and then check if there is a crossing. First cross from the available vector, then if it becomes empty and there is still some quantity to cross cross from the botom levels, then move to the map. Now move things from map to the vector. Finally update the tick according to whether the trade has occured or not
void HalfBookMBO::handle_crossing_on_add(Price px,
										 Size& qty,
										 ExchOrderID order_id,
										 std::queue<GeneratedTrade>& generated_trades,
										 TickInfo& tick_info) {
	if (m_top_levels.get_num_lvls_filled() == 0) {
		return;
	} else if (!m_top_levels.is_price_crossing(px, m_top_levels.getBestPrice())) {
		return;
	}
	Size qty_placed = qty;
	Volume volume_traded
		= m_top_levels.try_crossing(px, qty, order_id, m_crossed_buffer, generated_trades, tick_info.m_tick_type);
	if ((m_top_levels.get_num_lvls_filled() == 0) && (qty > 0)) {
		volume_traded += try_crossing_on_bottom_levels(px, qty, order_id, generated_trades, tick_info.m_tick_type);
	}
	int levels_needed = ORDER_BOOK_SIZE - m_top_levels.m_num_lvls_filled;
	bool is_map_non_empty;
	while (levels_needed--) {
		is_map_non_empty = move_from_map_to_vec();
		if (!is_map_non_empty) {
			break;
		}
	}
	if (qty_placed != qty) {
		Size qty_crossed = qty_placed - qty;
		if (tick_info.m_tick_type == TickType::newOrderCross || tick_info.m_tick_type == TickType::modOrderCross) {
			tick_info.m_qty = qty_placed;
			tick_info.m_price = px;
			tick_info.m_Info.m_imp_trade_info.m_qty = qty_crossed;
			tick_info.m_Info.m_imp_trade_info.m_price = (volume_traded / qty_crossed);
			tick_info.m_Info.m_imp_trade_info.m_aggressor_order_id = order_id;
			tick_info.m_side = (m_side == BookSide::ask) ? BookSide::bid : BookSide::ask;
		} else {
			tick_info.m_qty = qty_placed - qty;
			tick_info.m_price = (volume_traded / tick_info.m_qty);
			if (m_side == BookSide::bid) {
				tick_info.m_side = BookSide::ask;
				tick_info.m_Info.m_trade_info.m_sell_order_id = order_id;
				tick_info.m_Info.m_trade_info.m_buy_order_id = 0;
			} else {
				tick_info.m_side = BookSide::bid;
				tick_info.m_Info.m_trade_info.m_buy_order_id = order_id;
				tick_info.m_Info.m_trade_info.m_sell_order_id = 0;
			}
		}
	}
}


// do the same in bottom level storage and update the generated_trades queue
Volume HalfBookMBO::try_crossing_on_bottom_levels(Price px,
												  Size& qty,
												  ExchOrderID order_id,
												  std::queue<GeneratedTrade>& generated_trades,
												  TickType tick_type) {
	if (m_rem_lvls_info.empty() || qty == 0) {
		return 0;
	}
	auto it = m_rem_lvls_info.begin();
	if (M_side_px(px) < M_side_px(it->second->px())) {
		return 0;
	}
	Volume trade_volume = 0;
	while (true) {
		// level_it_t lvl_it = m_rem_lvls_info.begin();
		auto lvl_it = m_rem_lvls_info.begin();

		if (lvl_it == m_rem_lvls_info.end()) {
			break;
		}

		Level* curr_lvl = lvl_it->second;
		if (this->M_side_px(px) < this->M_side_px(it->second->px())) 
		{
			auto ord_it = (curr_lvl->m_order_list).begin();
			while (ord_it != (curr_lvl->m_order_list).end()) {
				Size trd_qty = std::min(qty, ord_it->qty());
				if (m_side == BookSide::bid) {
					generated_trades.push(
						{ord_it->order_id(), order_id, curr_lvl->px(), trd_qty, AggressorSide::sell, tick_type});
				} else {
					generated_trades.push(
						{order_id, ord_it->order_id(), curr_lvl->px(), trd_qty, AggressorSide::buy, tick_type});
				}
				trade_volume += (curr_lvl->px()) * (trd_qty);
				qty -= trd_qty;
				curr_lvl->m_uncrossed_qty -= trd_qty;
				if (qty == 0) {
					break;
				}
				++ord_it;
			}
		} else {
			break;
		}

		if (curr_lvl->m_uncrossed_qty == 0) {
			m_crossed_buffer.push_back(curr_lvl);
			m_rem_lvls_info.erase(m_rem_lvls_info.begin());
		}

		if (qty == 0) {
			break;
		}
	}
	return trade_volume;
}

// basically undo all the trades, for each level, set qty = uncrossed_qty and finally clear the crossed buffer
void HalfBookMBO::clear_crossed_buffer() {
	m_top_levels.undo_top_level_crossing();
	for (Level* lvl : m_crossed_buffer) {
		lvl->m_uncrossed_qty = lvl->qty();
		add_level_to_required_partition(*lvl);
	}
	m_crossed_buffer.clear();
	// Since we are undoing all trades, so clearing completely
}


// simply add order by creating a nw level and addign that level to the vec and published book

void HalfBookMBO::add_order(ExchOrderID order_id, Price px, Size qty, Size qty_remaining) {
	auto order_info_it = m_order_info.try_emplace(order_id, order_id, px, qty, m_side);
	ZR_ASSERT(order_info_it.second);
	OrderInfo& order_info = order_info_it.first->second;
	try_create_new_level(order_info, qty_remaining);
}

// Doubt sort of - basic idea is that amend order changes some things based on whether order_id price and given price are same - basically matching
void HalfBookMBO::amend_order(ExchOrderID order_id,
							  Price px,
							  Size qty,
							  Size qty_remaining,
							  Price& old_px,
							  Size& old_qty,
							  int8_t& old_level) {
								if (m_order_info.find(order_id) != m_order_info.end()) {

		OrderInfo& order_info = meta::remove_const(m_order_info.at(order_id));
		const bool px_same = (px == order_info.px());
		LevelContext src_lvl_ctx{*this, order_info.px(), false};
		Level& l_src_lvl = src_lvl_ctx.level();
		old_px = order_info.px();
		old_qty = order_info.qty();
		if (px_same) {
			ZR_ASSERT_INFO((qty == qty_remaining),
						   ZR_CONCAT << "NO price change but qty crossed; order: " << order_id << " " << qty << " "
									 << qty_remaining);
			if (qty > order_info.qty()) {
				l_src_lvl.amend_order_qty(order_info, qty, (qty - order_info.qty()));
				// order_info.qty changes in amend_order_qty, so above comparision shd be done before the change
				move_order_to_last(order_info, l_src_lvl);
			} else {
				l_src_lvl.amend_order_qty(order_info, qty, (qty - order_info.qty()));
			}
			m_top_levels.update_published_book(l_src_lvl);
			old_level = m_top_levels.get_last_affected_lvl();
		} else {
			old_level = delete_order_from_level(order_info, l_src_lvl, order_info.qty());
			order_info.m_px = px;
			order_info.m_qty = qty;
			order_info.fast_reset_to_null();
			try_create_new_level(order_info, qty_remaining);
		}
		ZR_ASSERT(order_info.px() == px);
		ZR_ASSERT(order_info.qty() == qty);
	} else {
		auto order_info_it = m_order_info.try_emplace(order_id, order_id, px, qty, m_side);
		ZR_ASSERT(order_info_it.second);
		OrderInfo& order_info = order_info_it.first->second;
		try_create_new_level(order_info, qty_remaining);
		old_px = 0;
		old_qty = 0;
		old_level = ORDER_BOOK_SIZE;
	}
}


// cancel order
// first construct the level and insert it in the vector, then delete from that vector
void HalfBookMBO::cancel_order(ExchOrderID order_id, TickInfo& tick_info) {
	if (m_order_info.find(order_id) != m_order_info.end()) {

		auto order_info_it = m_order_info.try_emplace(order_id, order_id, -1.0f, 0.0, m_side);
		OrderInfo& order_info = order_info_it.first->second;
		ZR_ASSERT(not order_info_it.second);
		LevelContext lvl_ctx{*this, order_info.px(), false};
		Level& l_lvl = lvl_ctx.level();
		tick_info.m_price = order_info.px();
		tick_info.m_qty = order_info.qty();
		tick_info.m_side = m_side;
		tick_info.m_Info.m_cxl_info = {order_id, -1};

		delete_order_from_level(order_info, l_lvl, order_info.qty());
		m_order_info.erase(order_id);
	}
}

// reduce min(current qty, given qty) and handle the cases where the entire quantity becomes zero
void HalfBookMBO::reduce_order_qty(OrderInfo& order_info, [[maybe_unused]] Price px, Size qty) {
#if 0
		// TODO{vibhanshu}: why is this check failing for some orders?
		if (m_side == BookSide::bid) {
			ZR_ASSERT_INFO(px <= order_info.px(), ZR_CONCAT << "bid side fill log: " << px << " : " << order_info 
					<< ": " << order_info.order_id());
		} else {
			ZR_ASSERT(m_side == BookSide::ask);
			ZR_ASSERT(order_info.px() <= px);
		}
#endif
	ZR_ASSERT_INFO((qty <= order_info.qty()),
				   ZR_CONCAT << "Order: " << order_info.order_id() << " " << qty << " " << order_info.qty());
	LevelContext lvl_ctx{*this, order_info.px(), false};
	Level& l_lvl = lvl_ctx.level();
	if (qty >= order_info.qty()) {
		delete_order_from_level(order_info, l_lvl, 0);
		// we are not updating the uncrossed qty here as we might have generated this trade or if ioc/market, we
		// do it later
		m_order_info.erase(order_info.order_id());
	} else {
		l_lvl.reduce_order_qty(order_info, qty);
		m_top_levels.update_published_book(l_lvl);
	}
}

// reduce the qty of an order given an order id by subtracting qty
bool HalfBookMBO::try_fill_order(ExchOrderID order_id, [[maybe_unused]] Price px, Size qty) {
	auto order_info_it = m_order_info.find(order_id);
	if (order_info_it == m_order_info.end()) {
		return false;
	} else {
		OrderInfo& order_info = order_info_it->second;
		reduce_order_qty(order_info, px, qty);
		return true;
	}
}

// not needed anymore
void HalfBookMBO::generate_trades_for_proxy(
	std::queue<GeneratedTrade>& generated_trades,
	ExchOrderID order_id
) {
	if (!is_our_order_id(order_id)) {
		return;
	}

	while (!generated_trades.empty()) {
		auto& trade = generated_trades.front();

		ZR_ASSERT_INFO(
			(trade.m_aggressor == AggressorSide::buy && m_side == BookSide::ask) ||
			(trade.m_aggressor == AggressorSide::sell && m_side == BookSide::bid),
			ZR_CONCAT << "Trade side and book side are ambiguous " << trade
		);

		ExchOrderID oid =
			(trade.m_aggressor == AggressorSide::buy)
				? trade.m_sell_order_id
				: trade.m_buy_order_id;

		try_fill_order(oid, trade.m_trd_price, trade.m_trd_qty);

		TradeListener::singleton().on_trade(
			trade.m_buy_order_id,
			trade.m_sell_order_id,
			trade.m_trd_qty,
			trade.m_trd_price
		);

		generated_trades.pop();
	}
}


// if we cannot find the order
bool HalfBookMBO::is_order_filled(ExchOrderID orderID) {
	return (m_order_info.find(orderID) == m_order_info.end());
}

void HalfBookMBO::reset_last_pkt_effect() {
	m_top_levels.reset_last_pkt_effect();
}

// given a snapshot vector, write from the vector level
void HalfBookMBO::write_l1_snapshot(l1_snapshot& lx_snapshot) {
	Level* lvl = m_top_levels.get_top_level();
	if (ZR_LIKELY(lvl != nullptr)) {
		if (m_side == BookSide::bid) {
			lx_snapshot.m_bid_px = lvl->px();
			lx_snapshot.m_bid_qty = lvl->m_uncrossed_qty;
		} else {
			lx_snapshot.m_ask_px = lvl->px();
			lx_snapshot.m_ask_qty = lvl->m_uncrossed_qty;
		}
	}
}

// more than l1 snapshot
void HalfBookMBO::write_snapshots(std::vector<lx_snapshot>& snaps, NumLevels num_levels) {
	ZR_ASSERT_INFO((num_levels <= ORDER_BOOK_SIZE) && (snaps.size() >= num_levels),
				   ZR_CONCAT << "Doesn't support for a snapshot greater than " << ORDER_BOOK_SIZE
							 << " levels and doesn't support if "
							 << "snaps size is less than num_levels " << num_levels << " "
							 << (static_cast<int>(snaps.size())));
	m_top_levels.write_book(snaps.data(), num_levels);
}

// for pointers, same as above
void HalfBookMBO::write_snapshots(lx_snapshot* snaps, NumLevels num_levels) {
	ZR_ASSERT_INFO((num_levels <= ORDER_BOOK_SIZE),
				   ZR_CONCAT << "Doesn't support for a snapshot greater than " << ORDER_BOOK_SIZE << " levels");
	m_top_levels.write_book(snaps, num_levels);
}

//
// BookMBO
//

BookMBO::BookMBO(
	const ExchInstrumentInfo& exch_instrument_info,
	ListenerDelegate listener
)
	: m_exch_instrument_info(exch_instrument_info),
	  m_listener(std::move(listener)),
	  m_is_proxy(s_app_info.use_proxy_exch_sim()) {
	m_half_books.m_bid.init(
		&m_l2_book.m_published_book.m_bid_book,
		&m_l2_book.m_tick_info,
		&m_listener
	);
	m_half_books.m_ask.init(
		&m_l2_book.m_published_book.m_ask_book,
		&m_l2_book.m_tick_info,
		&m_listener
	);
}

// simple printing


// simple verification
void BookMBO::verify_published_book() {
	m_half_books[BookSide::bid].verify_published_book();
	m_half_books[BookSide::ask].verify_published_book();
}

// resetting changes done by last packet
void BookMBO::reset_last_pkt_effect() {
	m_half_books[BookSide::bid].reset_last_pkt_effect();
	m_half_books[BookSide::ask].reset_last_pkt_effect();
}

// not implemented here
void BookMBO::set_last_trade_tick_info(const exch::nse::MktDataPacket& mktDataPacket) {
	(void)mktDataPacket;
}

// check for which levels are filled/ affected both in ask side and bid side
void BookMBO::set_levels_filled_info() {
	m_l2_book.m_tick_info.m_bid_filled_lvls = m_half_books[BookSide::bid].get_top_filled_lvls();
	m_l2_book.m_tick_info.m_ask_filled_lvls = m_half_books[BookSide::ask].get_top_filled_lvls();
	m_l2_book.m_tick_info.m_bid_effected_lvl = m_half_books[BookSide::bid].get_last_affected_lvl();
	m_l2_book.m_tick_info.m_ask_effected_lvl = m_half_books[BookSide::ask].get_last_affected_lvl();
}


// simple
void BookMBO::reset_levels_filled_info() {
	m_l2_book.m_tick_info.m_bid_effected_lvl = ORDER_BOOK_SIZE;
	m_l2_book.m_tick_info.m_ask_effected_lvl = ORDER_BOOK_SIZE;
}

// clear the resources
void BookMBO::clear() {
	m_lastTickInfo = exch::nse::MktDataPacket();
	m_last_time_stamp_exch = utc_nanos_t();
	m_all_orders.clear();
	m_aggressive_order_side = AggressorSide::none;
	m_trade_aggressor = exch::nse::OrderType::NONE;
	m_last_seen_order_id = 0;
	m_is_crossed = false;
	while (!m_generated_trades.empty()) {
		m_generated_trades.pop();
	}
	m_l2_book.clear();
	m_last_trd_price = 0;
	m_last_trd_qty = 0;
	boost::mp11::mp_for_each<book_side_helper_t::values_t>([this](const auto c_side) {
		m_half_books[c_side].clear();
	});
}

// based on side, use halfbook functions
Size BookMBO::handle_crossing_on_add(Price px, Size qty, BookSide side, ExchOrderID order_id, TickInfo& tick_info) {
	ZR_ASSERT_INFO(m_generated_trades.empty(), "There shd be no generated trades when you see a new/modify order ");
	BookSide opp_side = (side == BookSide::bid) ? BookSide::ask : BookSide::bid;
	m_half_books[opp_side].handle_crossing_on_add(px, qty, order_id, m_generated_trades, tick_info);
	return qty;
}

// same, based on halfbook function 
void BookMBO::try_crossing_for_order(ExchOrderID order_id, BookSide side, TickInfo& tick_info) {
	const auto& order_info = m_half_books[side].get_order(order_id);
	Size qty_remaining = handle_crossing_on_add(order_info.px(), order_info.qty(), side, order_id, tick_info);
	m_aggressor_tick.m_qty = qty_remaining;
	m_half_books[side].reduce_uncrossed_qty(order_info.px(), (order_info.qty() - qty_remaining));
}



// HERE:::: continue
AggressorSide
BookMBO::validate_generated_trades(OrderInfo* buy_order_info, OrderInfo* sell_order_info, Price trd_px, Size trd_qty) {
	auto buy_order_id = buy_order_info->order_id();
	auto sell_order_id = sell_order_info->order_id();

	if (ZR_UNLIKELY(m_generated_trades.empty())) {
		Price buy_px = buy_order_info->px();
		Price sell_px = sell_order_info->px();
		m_half_books[BookSide::bid].reduce_order_qty(*buy_order_info, trd_px, trd_qty);
		m_half_books[BookSide::ask].reduce_order_qty(*sell_order_info, trd_px, trd_qty);
		m_half_books[BookSide::bid].reduce_uncrossed_qty(buy_px, trd_qty);
		m_half_books[BookSide::ask].reduce_uncrossed_qty(sell_px, trd_qty);
		if (m_apply_crossing) {
			ZR_INFO << "Generated Trades are empty but we see a trade " << buy_order_id << " " << sell_order_id << " "
					<< trd_qty << " " << trd_px;
		}
		return AggressorSide::none;
	}

	bool is_trade_matched
		= ((m_generated_trades.front().m_buy_order_id == buy_order_id)
		   && (m_generated_trades.front().m_sell_order_id == sell_order_id)
		   && (m_generated_trades.front().m_trd_price == trd_px) && (m_generated_trades.front().m_trd_qty == trd_qty));
	AggressorSide aggressor = m_generated_trades.front().m_aggressor;
	if (ZR_LIKELY(is_trade_matched)) {
		m_generated_trades.pop();
		m_half_books[BookSide::bid].reduce_order_qty(*buy_order_info, trd_px, trd_qty);
		m_half_books[BookSide::ask].reduce_order_qty(*sell_order_info, trd_px, trd_qty);
	} else {
		// ZR_INFO << "First entry of generated trade is "
		//         << "not matching with exchange trade " << m_generated_trades.front() << " " << buy_order_id << " "
		//         << sell_order_id << " " << trd_qty << " " << trd_px;
		ExchOrderID aggressor_id = 0;
		TickType trade_reason = TickType::tradeMsg;
		apply_cancel_on_generated_trades(aggressor_id, trade_reason);
		// This cancel tick is not going to be sent to strategy, cross already generated for unexpected trade
		bool aggressor_removed = (aggressor_id == buy_order_id) && (trd_qty >= buy_order_info->qty());
		aggressor_removed
			= aggressor_removed || ((aggressor_id == sell_order_id) && (trd_qty >= sell_order_info->qty()));
		Price buy_px = buy_order_info->px();
		Price sell_px = sell_order_info->px();
		m_half_books[BookSide::bid].reduce_order_qty(*buy_order_info, trd_px, trd_qty);
		m_half_books[BookSide::ask].reduce_order_qty(*sell_order_info, trd_px, trd_qty);
		m_half_books[BookSide::bid].reduce_uncrossed_qty(buy_px, trd_qty);
		m_half_books[BookSide::ask].reduce_uncrossed_qty(sell_px, trd_qty);
		if (!aggressor_removed) {
			m_ticks_buffer[0].m_tick_type = trade_reason;
			try_crossing_for_order(aggressor_id,
								   (aggressor == AggressorSide::buy) ? BookSide::bid : BookSide::ask,
								   m_ticks_buffer[0]);
		}
	}
	if (m_generated_trades.empty()) {
		m_send_aggressor_tick = true;
	}
	return aggressor;
}

void BookMBO::apply_cancel_on_generated_trades(ExchOrderID& aggressor_id, TickType& aggressor_trade_reason) {
	Volume cancel_volume = 0;
	Size cancel_qty = 0;
	auto& tick_info = m_l2_book.m_tick_info;
	while (!m_generated_trades.empty()) {
		GeneratedTrade& trade = m_generated_trades.front();
		aggressor_id = (trade.m_aggressor == AggressorSide::buy) ? trade.m_buy_order_id : trade.m_sell_order_id;
		tick_info.m_side = (trade.m_aggressor == AggressorSide::buy) ? BookSide::bid : BookSide::ask;
		aggressor_trade_reason = trade.m_trd_reason;
		cancel_volume += (trade.m_trd_price) * (trade.m_trd_qty);
		cancel_qty += (trade.m_trd_qty);
		m_generated_trades.pop();
	}
	tick_info.m_tick_type = TickType::cxlOrderCross;
	tick_info.m_qty = cancel_qty;
	tick_info.m_price = (cancel_volume / cancel_qty);
	m_half_books[BookSide::bid].clear_crossed_buffer();
	m_half_books[BookSide::ask].clear_crossed_buffer();
}

void BookMBO::generate_proxy_trade(GeneratedTrade trade) {
	m_half_books[BookSide::bid].try_fill_order(trade.m_buy_order_id, trade.m_trd_price, trade.m_trd_qty);
	m_half_books[BookSide::ask].try_fill_order(trade.m_sell_order_id, trade.m_trd_price, trade.m_trd_qty);
	TradeListener::singleton().on_trade(trade.m_buy_order_id,
										trade.m_sell_order_id,
										trade.m_trd_qty,
										trade.m_trd_price);
	if (send_proxy_trade_ticks) {
		TickInfo& tick_info = m_l2_book.m_tick_info;
		tick_info.m_price = trade.m_trd_price;
		tick_info.m_qty = trade.m_trd_qty;
		tick_info.m_side = (trade.m_aggressor == AggressorSide::buy) ? (BookSide::bid) : (BookSide::ask);
		tick_info.m_tick_type = trade.m_trd_reason;
		if (trade.m_trd_reason == ::TickType::newOrderCross || trade.m_trd_reason == ::TickType::modOrderCross) {
			tick_info.m_tick_type = ::TickType::tradeMsg;
		}
		tick_info.m_Info.m_trade_info.m_buy_order_id = trade.m_buy_order_id;
		tick_info.m_Info.m_trade_info.m_sell_order_id = trade.m_sell_order_id;
		set_levels_filled_info();
		send_listener_cb();
	}
}

// Called only in proxy mode from handle_market_order & handle_ioc_order
// dont want to send aggressor_cb at end for above since already sent before handling
void BookMBO::clear_trades_from_list() {
	while (!m_generated_trades.empty()) {
		GeneratedTrade trade = m_generated_trades.front();
		generate_proxy_trade(trade);
		m_generated_trades.pop();
	}
}

void BookMBO::clear_trade_from_list(ExchOrderID buy_order_id,
									ExchOrderID sell_order_id,
									Price trd_px) { // Called only in proxy mode
	while (!m_generated_trades.empty()) {
		GeneratedTrade trade = m_generated_trades.front();
		generate_proxy_trade(trade);
		m_generated_trades.pop();
		if ((buy_order_id == trade.m_buy_order_id) && (sell_order_id == trade.m_sell_order_id)
			&& (trade.m_trd_price == trd_px)) {
			if (m_generated_trades.empty()) {
				m_send_aggressor_tick = true;
			}
			return;
		} else if (m_generated_trades.empty()) {
			send_aggressor_cb();
			return;
		}
	}
}

void BookMBO::clear_unrelated_trades(ExchOrderID buy_order_id, ExchOrderID sell_order_id) { // Called only in proxy mode
	while (!m_generated_trades.empty()) {
		GeneratedTrade trade = m_generated_trades.front();
		if ((buy_order_id == trade.m_buy_order_id) || (sell_order_id == trade.m_sell_order_id)) {
			return;
		}
		generate_proxy_trade(trade);
		m_generated_trades.pop();
		if (m_generated_trades.empty()) {
			send_aggressor_cb();
		}
	}
}

void BookMBO::send_aggressor_cb() {
	if ((m_aggressor_tick.m_qty == 0) && (m_aggressor_tick.m_tick_type == TickType::newOrderMsg)) {
		return;
	}
	auto& tick_info = m_l2_book.m_tick_info;
	if (m_aggressor_tick.m_qty != 0) {
		tick_info.copy(m_aggressor_tick);
		if (tick_info.m_side == BookSide::bid) {
			tick_info.m_bid_effected_lvl = 0;
		} else {
			tick_info.m_ask_effected_lvl = 0;
		}
		send_listener_cb();
		return;
	}
	tick_info.change_mod_to_cancel(m_aggressor_tick);
	send_listener_cb();
}

void BookMBO::send_listener_cb() {
	m_listener();
}

void BookMBO::initialise_tick_info_object(const exch::nse::MktDataPacket& packet) {
	m_lastTickInfo = packet;
	auto& tick_info = m_l2_book.m_tick_info;
	tick_info.m_exanic_time = packet.m_header.m_recv_time;
	tick_info.m_exch_time = packet.m_header.m_exch_time;
	tick_info.m_recv_time = packet.m_header.m_consume_time;
	tick_info.m_ltp = m_last_trd_price;
	tick_info.m_ltq = m_last_trd_qty;
	tick_info.m_bid_effected_lvl = ORDER_BOOK_SIZE;
	tick_info.m_ask_effected_lvl = ORDER_BOOK_SIZE;
	tick_info.m_is_exch_tick = true;
	reset_last_pkt_effect();
}

void BookMBO::add_order(utc_nanos_t time_stamp, BookSide side, ExchOrderID order_id, Price px, Size qty) {
	Time t1 = shrink(Timer::getTimeRtdsc());
	m_curr_order_id = order_id;
	if (ZR_UNLIKELY(m_is_proxy)) {
		clear_trade_from_list(0, 0);
	}
	auto& tick_info = m_l2_book.m_tick_info;
	tick_info.m_tick_type = TickType::newOrderCross;
	Size qty_remaining = qty;
	if (m_apply_crossing) {
		qty_remaining = handle_crossing_on_add(px, qty, side, order_id, tick_info);
	}
	m_half_books[side].add_order(order_id, px, qty, qty_remaining);
	set_levels_filled_info();
	Time t2 = shrink(Timer::getTimeRtdsc());
	LatencyRecorder::singleton().record(LatencyRecord::AddToBook, t2 - t1);
	if (qty_remaining != qty) {
		send_listener_cb();
	}
	if (ZR_UNLIKELY(m_is_proxy)) {
		m_all_orders.try_emplace(order_id, qty);
	}
	m_last_time_stamp_exch = time_stamp;
	if (order_id > 0) {
		m_last_seen_order_id = order_id;
	}
	if (m_generated_trades.empty()) {
		tick_info.create_new_tick(order_id, px, qty_remaining, side);
		send_listener_cb();
	} else {
		m_aggressor_tick.create_new_tick(order_id, px, qty_remaining, side);
	}
}

void BookMBO::amend_order(utc_nanos_t time_stamp, BookSide side, ExchOrderID order_id, Price px, Size qty) {
	Time t1 = shrink(Timer::getTimeRtdsc());
	m_curr_order_id = order_id;
	if (ZR_UNLIKELY(m_is_proxy)) {
		clear_trade_from_list(0, 0);
	}
	auto& tick_info = m_l2_book.m_tick_info;
	tick_info.m_tick_type = TickType::modOrderCross;
	Size qty_remaining = qty;
	if (m_apply_crossing) {
		qty_remaining = handle_crossing_on_add(px, qty, side, order_id, tick_info);
	}
	Price old_px = 0;
	Size old_qty = 0;
	int8_t old_level = -1;
	m_half_books[side].amend_order(order_id, px, qty, qty_remaining, old_px, old_qty, old_level);
	set_levels_filled_info();
	Time t2 = shrink(Timer::getTimeRtdsc());
	LatencyRecorder::singleton().record(LatencyRecord::ModToBook, t2 - t1);
	if (qty_remaining != qty) {
		send_listener_cb();
	}
	if (ZR_UNLIKELY(m_is_proxy)) {
		m_all_orders[order_id] = qty;
	}
	m_last_time_stamp_exch = time_stamp;
	TickInfo& order_tick_info = (m_generated_trades.empty()) ? tick_info : m_aggressor_tick;
	if (old_px == 0) {
		order_tick_info.create_new_tick(order_id, px, qty_remaining, side);
	} else {
		order_tick_info.create_mod_without_info(px, qty_remaining, side);
		order_tick_info.m_Info.m_mod_info = {old_px, old_qty, order_id};
	}
	if (order_id > 0) {
		m_last_seen_order_id = order_id;
	}
	if (m_generated_trades.empty()) {
		send_listener_cb();
	} else {
		auto& effected_lvl
			= (side == BookSide::bid) ? order_tick_info.m_bid_effected_lvl : order_tick_info.m_ask_effected_lvl;
		effected_lvl = old_level;
	}
}

void BookMBO::cancel_order(utc_nanos_t time_stamp, BookSide side, ExchOrderID order_id) {
	Time t1 = shrink(Timer::getTimeRtdsc());
	m_curr_order_id = order_id;
	ExchOrderID aggressor_id = 0;
	TickType generated_trds_reason = TickType::newOrderCross;
	TickType cancel_reason = TickType::cancelOrderMsg;
	if (ZR_UNLIKELY(m_is_proxy)) {
		clear_unrelated_trades(((side == BookSide::bid) ? order_id : 0), ((side == BookSide::ask) ? order_id : 0));
	}
	if (!m_generated_trades.empty()) {
		apply_cancel_on_generated_trades(aggressor_id, generated_trds_reason);
		m_l2_book.m_tick_info.m_Info.m_cxl_info = {order_id, aggressor_id};
		cancel_reason = TickType::cxlOrderSelfTrade;
	}
	m_ticks_buffer[0].m_tick_type = cancel_reason;
	m_half_books[side].cancel_order(order_id, m_ticks_buffer[0]);
	m_ticks_buffer[1].m_Info.m_imp_trade_info.m_qty = 0;
	if ((aggressor_id != 0) && (aggressor_id != order_id)) {
		m_ticks_buffer[1].m_tick_type = generated_trds_reason;
		try_crossing_for_order(aggressor_id,
							   (side == BookSide::bid) ? BookSide::ask : BookSide::bid,
							   m_ticks_buffer[1]);
		if (m_generated_trades.empty()) {
			m_send_aggressor_tick = true;
		}
	}
	set_levels_filled_info();
	Time t2 = shrink(Timer::getTimeRtdsc());
	LatencyRecorder::singleton().record(LatencyRecord::CxlToBook, t2 - t1);
	if (cancel_reason == TickType::cxlOrderSelfTrade) {
		send_listener_cb();
		reset_levels_filled_info();
	}
	m_l2_book.m_tick_info.copy(m_ticks_buffer[0]);
	send_listener_cb();
	if ((cancel_reason == TickType::cxlOrderSelfTrade) && (m_ticks_buffer[1].m_Info.m_imp_trade_info.m_qty != 0)) {
		m_l2_book.m_tick_info.copy(m_ticks_buffer[1]);
		send_listener_cb();
	} else if (m_send_aggressor_tick) {
		send_aggressor_cb();
		m_send_aggressor_tick = false;
	}
	if (ZR_UNLIKELY(m_is_proxy)) {
		m_all_orders.erase(order_id);
	}

	m_last_time_stamp_exch = time_stamp;
}

void BookMBO::on_trade(utc_nanos_t time_stamp,
					   ExchOrderID buy_order_id,
					   ExchOrderID sell_order_id,
					   Price trade_px,
					   Size trade_qty) {
	Time t1 = shrink(Timer::getTimeRtdsc());
	m_curr_order_id = 1; // just to avoid listener callback for backtest orders
	m_last_trd_price = trade_px;
	m_last_trd_qty = trade_qty;
	TickType& trade_tick_type = m_l2_book.m_tick_info.m_tick_type;
	trade_tick_type = TickType::tradeMsg;
	[[maybe_unused]] bool is_premarket = time_stamp.nanos_ref() < m_session_start_time_int;
	if ((!m_apply_crossing) || ZR_LIKELY(!m_is_proxy)) {
		OrderInfo* buy_order_info = m_half_books[BookSide::bid].get_order_ptr(buy_order_id);
		OrderInfo* sell_order_info = m_half_books[BookSide::ask].get_order_ptr(sell_order_id);
		bool found_bid = (buy_order_info != nullptr);
		bool found_ask = (sell_order_info != nullptr);
		ZR_ASSERT_INFO(is_premarket || (found_bid || found_ask),
					   ZR_CONCAT << "Trade orders not found: " << found_bid << ":" << found_ask
								 << ", order_id:" << buy_order_id << ":" << sell_order_id);
		if (found_bid && found_ask) {
			if (validate_generated_trades(buy_order_info, sell_order_info, trade_px, trade_qty)
				== AggressorSide::sell) {
				m_trade_aggressor = exch::nse::OrderType::SELL;
			} else {
				m_trade_aggressor = exch::nse::OrderType::BUY;
			}
		} else if (found_bid) {
			ZR_ASSERT_INFO(m_generated_trades.empty(),
						   ZR_CONCAT << "There are generated trades while we see some other trade " << buy_order_id
									 << " " << sell_order_id);
			m_trade_aggressor = exch::nse::OrderType::SELL;
			m_half_books[BookSide::bid].reduce_order_qty(*buy_order_info, trade_px, trade_qty);
			m_half_books[BookSide::bid].reduce_uncrossed_qty(trade_px, trade_qty);
			if (sell_order_id == 0) {
				trade_tick_type = TickType::iocOrderCross;
			} else {
				trade_tick_type = TickType::mktOrderCross;
			}
			// need to reduce here as we have not generated the trade
		} else if (found_ask) {
			ZR_ASSERT_INFO(m_generated_trades.empty(),
						   ZR_CONCAT << "There are generated trades while we see some other trade " << buy_order_id
									 << " " << sell_order_id);
			m_trade_aggressor = exch::nse::OrderType::BUY;
			m_half_books[BookSide::ask].reduce_order_qty(*sell_order_info, trade_px, trade_qty);
			m_half_books[BookSide::ask].reduce_uncrossed_qty(trade_px, trade_qty);
			if (buy_order_id == 0) {
				trade_tick_type = TickType::iocOrderCross;
			} else {
				trade_tick_type = TickType::mktOrderCross;
			}
		}
	} else {
		const bool found_bid = this->does_order_id_exist(buy_order_id, trade_qty);
		const bool found_ask = this->does_order_id_exist(sell_order_id, trade_qty);
		if (found_bid && found_ask) {
			// ZR_ASSERT_INFO((m_half_books[BookSide::bid].is_order_filled(buy_order_id)
			//                 || m_half_books[BookSide::ask].is_order_filled(sell_order_id)),
			//                ZR_CONCAT << "Cannot have both the order ids of trade be found with us and they have "
			//                             "non-zero quantity to be filled "
			//                          << buy_order_id << " " << sell_order_id);
			if (m_last_seen_order_id == buy_order_id) {
				m_trade_aggressor = exch::nse::OrderType::BUY;
			} else {
				m_trade_aggressor = exch::nse::OrderType::SELL;
			}
			clear_trade_from_list(buy_order_id, sell_order_id, trade_px);
			if ((m_generated_trades.empty()) && (!m_send_aggressor_tick)) {
				trade_tick_type = TickType::tradeMsg;
			}
		} else {
			clear_trade_from_list(0, 0);
			ZR_ASSERT_INFO(is_premarket || found_bid || found_ask,
						   ZR_CONCAT << "Both the orders are not found which is not possible: " << buy_order_id << ", "
									 << sell_order_id << ", " << trade_px << ", " << trade_qty);
			if (found_bid) {
				if (sell_order_id == 0) {
					Size qty = trade_qty;
					this->handle_ioc_order(time_stamp, BookSide::ask, sell_order_id, trade_px, qty);
				} else {
					this->handle_market_order(time_stamp, BookSide::ask, sell_order_id, trade_qty);
				}
				m_trade_aggressor = exch::nse::OrderType::SELL;
			} else if (found_ask) {
				if (buy_order_id == 0) {
					Size qty = trade_qty;
					this->handle_ioc_order(time_stamp, BookSide::bid, buy_order_id, trade_px, qty);
				} else {
					this->handle_market_order(time_stamp, BookSide::bid, buy_order_id, trade_qty);
				}
				m_trade_aggressor = exch::nse::OrderType::BUY;
			} else {
				return;
			}
		}
	}
	Time t2 = shrink(Timer::getTimeRtdsc());
	LatencyRecorder::singleton().record(LatencyRecord::TrdToBook, t2 - t1);

	m_last_time_stamp_exch = time_stamp;
	if (ZR_LIKELY(!m_is_proxy) || !send_proxy_trade_ticks) {
		TickInfo& tick_info = m_l2_book.m_tick_info;
		tick_info.m_price = trade_px;
		tick_info.m_qty = trade_qty;
		tick_info.m_side = (m_trade_aggressor == exch::nse::OrderType::BUY) ? (BookSide::bid) : (BookSide::ask);
		tick_info.m_tick_type = trade_tick_type;
		tick_info.m_Info.m_trade_info.m_buy_order_id = buy_order_id;
		tick_info.m_Info.m_trade_info.m_sell_order_id = sell_order_id;
		set_levels_filled_info();
		send_listener_cb();
	}
	if (m_send_aggressor_tick) {
		send_aggressor_cb();
		m_send_aggressor_tick = false;
	}
}

void BookMBO::handle_market_order(utc_nanos_t time_stamp, BookSide side, ExchOrderID order_id, Size qty) {
	(void)time_stamp;
	// Need to give extreme prices for order as its a market order and we want complete fill
	Size ans = 2;
	auto& tick_info = m_l2_book.m_tick_info;
	tick_info.m_tick_type = TickType::mktOrderCross;
	if (side == BookSide::bid) {
		ans = handle_crossing_on_add(INT64_MAX - 2, qty, side, order_id, tick_info);
	} else {
		ans = handle_crossing_on_add(0, qty, side, order_id, tick_info);
	}
	clear_trades_from_list();
	// ZR_ASSERT_INFO((ans == 0), ZR_CONCAT << "Market order shd be completely filled " << qty);
	(void)ans;
}

void BookMBO::handle_ioc_order(utc_nanos_t time_stamp, BookSide side, ExchOrderID order_id, Price px, Size& qty) {
	(void)time_stamp;
	m_l2_book.m_tick_info.m_tick_type = TickType::iocOrderCross;
	qty = handle_crossing_on_add(px, qty, side, order_id, m_l2_book.m_tick_info);
	clear_trades_from_list();
}

bool BookMBO::does_order_id_exist(ExchOrderID orderID, Size trade_qty) {
	auto is_found = (m_all_orders.find(orderID) != m_all_orders.end());
	if (is_found) {
		m_all_orders[orderID] -= trade_qty;
		ZR_ALWAYS_ASSERT_INFO((m_all_orders[orderID] >= 0), ZR_CONCAT << "Filled qty can't be > available " << orderID);
		if (m_all_orders.at(orderID) == 0) {
			m_all_orders.erase(orderID);
		}
	}
	return is_found;
}

}

		
ZR_MDS_END
