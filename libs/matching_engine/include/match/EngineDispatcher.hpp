#pragma once

#include <cstdint>
#include <concepts>
#include <span>
#include <array>
#include "Protocol.hpp"
#include "PriceBook.hpp"
#include "MatchingEngine.hpp"
#include "spsc_ring_buffer/SpScRingBuffer.hpp"

namespace matching_engine {

template <
  size_t MaxOrders = 131072, 
  size_t MaxPriceLevels = 4096, 
  size_t QueueCapacity = 1024
>
class EngineDispatcher {
public:
  // Fixed: Conformed strictly to your two-parameter production ring buffer layout
  using InboundQueue = spsc_ring_buffer::SpScRingBuffer<OrderRequest, QueueCapacity>;

  EngineDispatcher(InboundQueue& inboundQueue) noexcept : 
    _inboundQueue(inboundQueue) {
    _reportBuffer.fill(ExecutionReport{});
  }

  EngineDispatcher(const EngineDispatcher&) = delete;
  EngineDispatcher& operator=(const EngineDispatcher&) = delete;

  inline size_t pollAndProcess() noexcept {
    auto eventHandler = [this](const OrderRequest& orderRequest) noexcept {
      size_t batchReportsGenerated = 0;
      
      _coreEngine.processOrder(
        orderRequest, 
        std::span<ExecutionReport>(_reportBuffer.data(), kMaxOutputReportsPerEvent), 
        batchReportsGenerated
      );

      if (batchReportsGenerated > 0) [[likely]] {
        broadcastExecutionReports(batchReportsGenerated);
      }
    };

    return _inboundQueue.popBatch(eventHandler, kProcessingBurstSize);
  }

  [[nodiscard]] inline const BookNode* inspectOrderState(uint64_t exchangeOrderId) const noexcept {
    return _coreEngine.inspectOrder(exchangeOrderId);
  }

private:
  static constexpr size_t kProcessingBurstSize = 16;         
  static constexpr size_t kMaxOutputReportsPerEvent = 2;    

  InboundQueue& _inboundQueue;
  MatchingEngine<MaxOrders, MaxPriceLevels> _coreEngine{};
  alignas(64) std::array<ExecutionReport, kMaxOutputReportsPerEvent> _reportBuffer{};

  [[gnu::always_inline]] inline void broadcastExecutionReports(size_t reportCount) noexcept {
    for (size_t i = 0; i < reportCount; ++i) {
      [[maybe_unused]] const auto& report = _reportBuffer[i];
      std::atomic_signal_fence(std::memory_order_release);
    }
  }
};

} // namespace matching_engine