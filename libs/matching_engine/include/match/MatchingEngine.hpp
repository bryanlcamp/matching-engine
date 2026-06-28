#pragma once

#include <memory>
#include <span>
#include <bit>
#include <algorithm>
#include "Protocol.hpp"
#include "PriceBook.hpp"

namespace matching_engine {

struct MatchContext {
  std::span<ExecutionReport> outboundReports; 
  size_t& reportCount;                        
  uint32_t remainingQty;                      
};

template <size_t MaxOrders = 131072, size_t MaxPriceLevels = 4096>
class MatchingEngine {
  static_assert(std::has_single_bit(MaxOrders), "MaxOrders layout capacity size boundary must be an exact power of 2");

public:
  MatchingEngine() : orderArena(std::make_unique<std::array<BookNode, MaxOrders>>()) {
    orderArena->fill(BookNode{});
  }

  MatchingEngine(const MatchingEngine&) = delete;
  MatchingEngine& operator=(const MatchingEngine&) = delete;

  inline void processOrder(const OrderRequest& orderRequest, 
                           std::span<ExecutionReport> outboundReports, 
                           size_t& reportCount) noexcept {
    
    if (orderRequest.operation == OrderOperation::Cancel) [[unlikely]] {
      executeCancel(orderRequest, outboundReports, reportCount);
      return;
    }

    if (orderRequest.priceInTicks >= static_cast<int32_t>(MaxPriceLevels) || orderRequest.priceInTicks < 0) [[unlikely]] {
      return;
    }

    if (orderRequest.side == Side::Buy) {
      processIncomingOrder<true>(orderRequest, outboundReports, reportCount);
    }
    else {
      processIncomingOrder<false>(orderRequest, outboundReports, reportCount);
    }
  }

  template <typename Self>
  [[nodiscard]] auto* inspectOrder(this Self&& self, uint64_t exchangeOrderId) noexcept {
    if (exchangeOrderId >= MaxOrders) [[unlikely]] return nullptr;
    auto* const orderPointer = &(*self.orderArena)[exchangeOrderId];
    return orderPointer->isActive() ? orderPointer : nullptr;
  }

private:
  using BookSide = matching_engine::PriceBook<MaxPriceLevels>;

  template <bool IsBuy>
  inline void processIncomingOrder(const OrderRequest& orderRequest, 
                                   std::span<ExecutionReport> outboundReports, 
                                   size_t& reportCount) noexcept {
    
    MatchContext ctx{outboundReports, reportCount, orderRequest.quantity};
    const int32_t limitPrice = orderRequest.priceInTicks;

    while (ctx.remainingQty > 0) {
      const size_t oppositePriceIndex = IsBuy ? priceBook.template getBestPriceIndex<false>() 
                                              : priceBook.template getBestPriceIndex<true>();

      if (oppositePriceIndex >= MaxPriceLevels) break;

      if constexpr (IsBuy) { 
        if (static_cast<int32_t>(oppositePriceIndex) > limitPrice) break; 
      }
      else { 
        if (static_cast<int32_t>(oppositePriceIndex) < limitPrice) break; 
      }

      auto& priceLevel = IsBuy ? priceBook.askPriceLevels[oppositePriceIndex] 
                               : priceBook.bidPriceLevels[oppositePriceIndex];
      
      uint32_t activeOrderIndex = priceLevel.headOrderIndex;

      while (activeOrderIndex != BookSide::invalidIndex && ctx.remainingQty > 0) {
        auto& activeBookOrder = (*orderArena)[activeOrderIndex];
        
        if (activeBookOrder.isActive()) [[likely]] {
          const uint32_t matchQty = std::min(ctx.remainingQty, activeBookOrder.quantity);

          ctx.remainingQty            -= matchQty;
          activeBookOrder.quantity    -= matchQty;
          activeBookOrder.filledQty   += matchQty;
          priceLevel.totalLayerVolume -= matchQty;

          const uint64_t currentMatchId = nextMatchId++;
          generateTradeReports(orderRequest, &activeBookOrder, activeOrderIndex, matchQty, currentMatchId, ctx);

          if (activeBookOrder.quantity == 0) {
            activeBookOrder.setActive(false);
            activeOrderIndex = activeBookOrder.getNextIndex();
            priceLevel.headOrderIndex = activeOrderIndex;
            
            if (activeOrderIndex != BookSide::invalidIndex) {
              (*orderArena)[activeOrderIndex].prevIdx = BookSide::invalidIndex;
            }
            else {
              priceLevel.tailOrderIndex = BookSide::invalidIndex;
            }
            priceLevel.orderCount--;
          }
        }
        else {
          activeOrderIndex = activeBookOrder.getNextIndex();
          priceLevel.headOrderIndex = activeOrderIndex;
        }
      }

      if (priceLevel.headOrderIndex == BookSide::invalidIndex) {
        if constexpr (IsBuy) {
          priceBook.clearPriceBit(priceBook.askBitmaskWords, oppositePriceIndex);
        }
        else {
          priceBook.clearPriceBit(priceBook.bidBitmaskWords, oppositePriceIndex);
        }
      }
    }

    if (ctx.remainingQty > 0) [[likely]] {
      bookUnexecutedRemainder(orderRequest, IsBuy ? Side::Buy : Side::Sell, ctx);
    }
  }

  // Fixed: Duplicate generateTradeReports block removed from this private space
  /**
   * @brief Emits transaction trade receipts back to outbound processing spans.
   */
  inline void generateTradeReports(const OrderRequest& orderRequest, 
                                   const BookNode* activeBookOrder, 
                                   uint32_t activeOrderIndex, 
                                   uint32_t qty, 
                                   uint64_t matchId, 
                                   MatchContext& ctx) noexcept {
    
    const size_t maxReports = ctx.outboundReports.size();
    
    // Emit Taker Execution Report Properties
    if (ctx.reportCount < maxReports) [[likely]] {
      ctx.outboundReports[ctx.reportCount++] = ExecutionReport{
        .clientOrderId      = orderRequest.clientOrderId, 
        .exchangeOrderId    = 0, 
        .matchId            = matchId,
        .matchQuantity      = qty, 
        .matchPriceInTicks  = activeBookOrder->priceInTicks, 
        .clientId           = orderRequest.clientId, 
        .isFullyFilled      = (ctx.remainingQty == 0)
      };
    }
    
    // Emit Maker Execution Report Properties
    if (ctx.reportCount < maxReports) [[likely]] {
      ctx.outboundReports[ctx.reportCount++] = ExecutionReport{
        .clientOrderId      = activeBookOrder->clientOrderId, 
        .exchangeOrderId    = activeOrderIndex, 
        .matchId            = matchId,
        .matchQuantity      = qty, 
        .matchPriceInTicks  = activeBookOrder->priceInTicks, 
        .clientId           = activeBookOrder->clientId, 
        .isFullyFilled      = (activeBookOrder->quantity == 0)
      };
    }
  }

  /**
   * @brief Safely registers unexecuted volume fractions into resting matrix slots.
   */
  inline void bookUnexecutedRemainder(const OrderRequest& orderRequest, Side orderSide, MatchContext& ctx) noexcept {
    // High-speed, branchless circular buffer masking avoids out-of-bounds array overflows
    const uint32_t assignedExchangeId = static_cast<uint32_t>(nextExchangeOrderId++ & (MaxOrders - 1));
    auto& bookedOrder = (*orderArena)[assignedExchangeId];

    // Initialize properties inside recycled slot matrix safely
    bookedOrder.clientOrderId = orderRequest.clientOrderId;
    bookedOrder.quantity      = ctx.remainingQty;
    bookedOrder.filledQty     = 0;
    bookedOrder.priceInTicks  = orderRequest.priceInTicks;
    bookedOrder.clientId      = orderRequest.clientId;
    bookedOrder.setNextIndex(BookSide::invalidIndex);
    bookedOrder.prevIdx       = BookSide::invalidIndex;
    bookedOrder.setActive(true);

    const bool isBid = (orderSide == Side::Buy);
    auto& priceLevel = isBid ? priceBook.bidPriceLevels[orderRequest.priceInTicks] 
                             : priceBook.askPriceLevels[orderRequest.priceInTicks];
    auto& maskWords  = isBid ? priceBook.bidBitmaskWords : priceBook.askBitmaskWords;

    if (priceLevel.tailOrderIndex == BookSide::invalidIndex) {
      priceLevel.headOrderIndex = assignedExchangeId;
      priceBook.setPriceBit(maskWords, orderRequest.priceInTicks);
    }
    else {
      bookedOrder.prevIdx = priceLevel.tailOrderIndex;
      (*orderArena)[priceLevel.tailOrderIndex].setNextIndex(assignedExchangeId);
    }

    priceLevel.tailOrderIndex = assignedExchangeId;
    priceLevel.totalLayerVolume += ctx.remainingQty;
    priceLevel.orderCount++;

    // Append placement acknowledgment tracking report details
    if (ctx.reportCount < ctx.outboundReports.size()) [[likely]] {
      ctx.outboundReports[ctx.reportCount++] = ExecutionReport{
        .clientOrderId      = orderRequest.clientOrderId, 
        .exchangeOrderId    = assignedExchangeId, 
        .matchId            = 0,
        .matchQuantity      = ctx.remainingQty, 
        .matchPriceInTicks  = orderRequest.priceInTicks, 
        .clientId           = orderRequest.clientId, 
        .isFullyFilled      = false
      };
    }
  }

  /**
   * @brief Performs HTML-free, deterministic O(1) unlinking operations to cancel active liquidity blocks.
   */
  inline void executeCancel(const OrderRequest& orderRequest, 
                            std::span<ExecutionReport> outboundReports, 
                            size_t& reportCount) noexcept {
    
    const uint64_t targetExchangeId = orderRequest.exchangeOrderId;
    if (targetExchangeId >= MaxOrders) [[unlikely]] return;

    auto& trackingOrder = (*orderArena)[targetExchangeId];
    // Enforce ownership validation constraints to prevent cross-client cancellation exploits
    if (!trackingOrder.isActive() || trackingOrder.clientId != orderRequest.clientId) [[unlikely]] return;

    trackingOrder.setActive(false);
    const uint32_t prev = trackingOrder.prevIdx;
    const uint32_t next = trackingOrder.getNextIndex();

    const bool isBid = (orderRequest.side == Side::Buy);
    auto& priceLevel = isBid ? priceBook.bidPriceLevels[trackingOrder.priceInTicks] 
                             : priceBook.askPriceLevels[trackingOrder.priceInTicks];
    auto& maskWords  = isBid ? priceBook.bidBitmaskWords : priceBook.askBitmaskWords;

    // Unlink this active entry from our double-linked intrusive ladder sequence list
    if (prev != BookSide::invalidIndex) {
      (*orderArena)[prev].setNextIndex(next);
    }
    else {
      priceLevel.headOrderIndex = next;
    }

    if (next != BookSide::invalidIndex) {
      (*orderArena)[next].prevIdx = prev;
    }
    else {
      priceLevel.tailOrderIndex = prev;
    }

    priceLevel.totalLayerVolume -= trackingOrder.quantity;
    priceLevel.orderCount--;
    
    // Deactivate tracking bit flags if no liquidity rests on this specific tick layer
    if (priceLevel.headOrderIndex == BookSide::invalidIndex) {
      priceBook.clearPriceBit(maskWords, trackingOrder.priceInTicks);
    }

    // Return cancellation validation report
    if (reportCount < outboundReports.size()) [[likely]] {
      outboundReports[reportCount++] = ExecutionReport {
        .clientOrderId      = orderRequest.clientOrderId, 
        .exchangeOrderId    = targetExchangeId, 
        .matchId            = 0,
        .matchQuantity      = trackingOrder.quantity, 
        .matchPriceInTicks  = trackingOrder.priceInTicks, 
        .clientId           = orderRequest.clientId, 
        .isFullyFilled      = false
      };
    }
  }

  std::unique_ptr<std::array<BookNode, MaxOrders>> orderArena; // Managed heap node matrix.
  BookSide priceBook;                                          // Sparse-dense bitmapped price ladder.
  uint32_t nextExchangeOrderId{1};                             // Monotonic order index allocation sequence.
  uint64_t nextMatchId{1};                                     // Trade sequence tracker identifier.
};
} // namespace matching_engine