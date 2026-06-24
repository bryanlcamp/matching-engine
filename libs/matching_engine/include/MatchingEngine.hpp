#pragma once

#include <vector>
#include <array>
#include <cstdint>
#include <algorithm>
#include <concepts>
#include <type_traits>

namespace hft_engine {

enum class Side : uint8_t { Buy = 0, Sell = 1 };
enum class OrderType : uint8_t { Limit = 0, Cancel = 1 };

struct OrderRequest {
    uint64_t  order_id;
    uint32_t  quantity;
    int32_t   price_ticks;
    Side      side;
    OrderType type;
};

struct ExecutionReport {
    uint64_t order_id;
    uint64_t counterparty_id;
    uint32_t match_quantity;
    int32_t  match_price;
    bool     is_fully_filled;
};

struct alignas(32) BookOrder {
    uint64_t order_id{0};
    uint32_t quantity{0};
    uint32_t filled_quantity{0};
    int32_t  price_ticks{0};
    uint32_t next_order_idx{0xFFFFFFFF}; 
    uint32_t prev_order_idx{0xFFFFFFFF}; 
};

template <size_t MaxOrders = 100'000, size_t MaxPriceLevels = 5000>
class MatchingEngine {
private:
    struct PriceLevel {
        uint32_t head_idx{0xFFFFFFFF};
        uint32_t tail_idx{0xFFFFFFFF};
        uint32_t total_volume{0};
    };

    std::vector<BookOrder> _order_arena;
    std::array<PriceLevel, MaxPriceLevels> _bids{};
    std::array<PriceLevel, MaxPriceLevels> _asks{};
    std::vector<uint32_t> _id_to_arena_idx;
    uint32_t _next_free_arena_idx{0};

public:
    MatchingEngine() {
        _order_arena.resize(MaxOrders);
        _id_to_arena_idx.resize(MaxOrders * 10, 0xFFFFFFFF); 
    }

    MatchingEngine(const MatchingEngine&) = delete;
    MatchingEngine& operator=(const MatchingEngine&) = delete;

    inline void processOrder(const OrderRequest& req, std::vector<ExecutionReport>& out_reports) noexcept {
        if (req.type == OrderType::Cancel) [[unlikely]] {
            executeCancel(req.order_id);
            return;
        }

        const size_t price_idx = static_cast<size_t>(req.price_ticks & (MaxPriceLevels - 1));

        if (req.side == Side::Buy) {
            matchOrBookOrder(req, _asks, _bids, price_idx, out_reports, std::less_equal<int32_t>{});
        } else {
            matchOrBookOrder(req, _bids, _asks, price_idx, out_reports, std::greater_equal<int32_t>{});
        }
    }

    template <typename Self>
    [[nodiscard]] auto* inspectOrder(this Self&& self, uint64_t order_id) noexcept {
        if (order_id >= self._id_to_arena_idx.size()) [[unlikely]] return nullptr;
        const uint32_t arena_idx = self._id_to_arena_idx[order_id];
        if (arena_idx == 0xFFFFFFFF) return nullptr;
        return &self._order_arena[arena_idx];
    }

private:
    template <typename BookSideCurrent, typename BookSideOpposite, typename CompareOp>
    inline void matchOrBookOrder(const OrderRequest& req, 
                                 BookSideCurrent& opposite_book, 
                                 BookSideOpposite& current_book,
                                 size_t price_idx,
                                 std::vector<ExecutionReport>& out_reports,
                                 CompareOp&& comp) noexcept {
        uint32_t remaining_qty = req.quantity;

        for (size_t opp_idx = 0; opp_idx < MaxPriceLevels; ++opp_idx) {
            auto& level = opposite_book[opp_idx];
            if (level.head_idx == 0xFFFFFFFF) continue;

            uint32_t active_order_idx = level.head_idx;
            auto* active_order = &_order_arena[active_order_idx];

            if (!comp(req.price_ticks, active_order->price_ticks)) break;

            while (active_order_idx != 0xFFFFFFFF && remaining_qty > 0) {
                active_order = &_order_arena[active_order_idx];
                const uint32_t match_qty = (remaining_qty < active_order->quantity) ? remaining_qty : active_order->quantity;

                remaining_qty -= match_qty;
                active_order->quantity -= match_qty;
                active_order->filled_quantity += match_qty;
                level.total_volume -= match_qty;

                out_reports.push_back(ExecutionReport{
                    .order_id = req.order_id,
                    .counterparty_id = active_order->order_id,
                    .match_quantity = match_qty,
                    .match_price = active_order->price_ticks,
                    .is_fully_filled = (remaining_qty == 0)
                });

                if (active_order->quantity == 0) {
                    uint32_t next_idx = active_order->next_order_idx;
                    level.head_idx = next_idx;
                    if (next_idx != 0xFFFFFFFF) {
                        _order_arena[next_idx].prev_order_idx = 0xFFFFFFFF;
                    } else {
                        level.tail_idx = 0xFFFFFFFF; 
                    }
                    _id_to_arena_idx[active_order->order_id] = 0xFFFFFFFF;
                    active_order_idx = next_idx;
                }
            }
            if (remaining_qty == 0) return;
        }

        if (remaining_qty > 0) [[likely]] {
            const uint32_t free_idx = _next_free_arena_idx++;
            auto& new_order = _order_arena[free_idx];
            new_order.order_id = req.order_id;
            new_order.quantity = remaining_qty;
            new_order.filled_quantity = 0;
            new_order.price_ticks = req.price_ticks;
            new_order.next_order_idx = 0xFFFFFFFF;

            auto& level = current_book[price_idx];
            if (level.tail_idx == 0xFFFFFFFF) {
                level.head_idx = free_idx;
                new_order.prev_order_idx = 0xFFFFFFFF;
            } else {
                new_order.prev_order_idx = level.tail_idx;
                _order_arena[level.tail_idx].next_order_idx = free_idx;
            }
            level.tail_idx = free_idx;
            level.total_volume += remaining_qty;
            _id_to_arena_idx[req.order_id] = free_idx;
        }
    }

    inline void executeCancel(uint64_t order_id) noexcept {
        const uint32_t arena_idx = _id_to_arena_idx[order_id];
        if (arena_idx == 0xFFFFFFFF) [[unlikely]] return;

        auto& order = _order_arena[arena_idx];
        uint32_t p_idx = order.prev_order_idx;
        uint32_t n_idx = order.next_order_idx;

        if (p_idx != 0xFFFFFFFF) _order_arena[p_idx].next_order_idx = n_idx;
        if (n_idx != 0xFFFFFFFF) _order_arena[n_idx].prev_order_idx = p_idx;

        _id_to_arena_idx[order_id] = 0xFFFFFFFF;
    }
};

} // namespace hft_engine