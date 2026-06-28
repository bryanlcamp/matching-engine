#include <iostream>
#include <chrono>
#include <thread>
#include <vector>
#include <array>
#include <span>

#include "spsc_ring_buffer/Platform.hpp"
#include "spsc_ring_buffer/SpScRingBuffer.hpp"
#include "spsc_ring_buffer/SpScRingBufferConsumer.hpp"

#include "match/Protocol.hpp"
#include "match/PriceBook.hpp"
#include "match/MatchingEngine.hpp"
#include "match/EngineDispatcher.hpp"

namespace {
  constexpr size_t maxOrders = 131072;
  constexpr size_t maxPriceLevels = 4096;
  constexpr size_t queueCapacity = 1024;

  // Fixed: Removed DiagnosticsMode template flag constraint parameter
  using SharedQueue = spsc_ring_buffer::SpScRingBuffer<matching_engine::OrderRequest, queueCapacity>;
}

int main() {
  std::cout << "[SYSTEM] Initializing Ultra-Low Latency Matching Engine Architecture..." << std::endl;

  SharedQueue inboundQueue;
  matching_engine::EngineDispatcher<maxOrders, maxPriceLevels, queueCapacity> engineDispatcher(inboundQueue);

  // Fixed: Silenced the unused parameter compiler warning block via [[maybe_unused]]
  auto consumerCallback = [&engineDispatcher]([[maybe_unused]] const matching_engine::OrderRequest& orderRequest) noexcept {
    engineDispatcher.pollAndProcess();
  };

  constexpr int engineCoreId = 1;
  spsc_ring_buffer::SpScRingBufferConsumer consumerWorker(inboundQueue, consumerCallback);
  consumerWorker.start(engineCoreId);

  std::cout << "[SYSTEM] Live Warm-Up Phase Engaged. Injecting Test Packets onto the Bus..." << std::endl;

  matching_engine::OrderRequest sampleBuyOrder{
    .clientOrderId = 5001,
    .exchangeOrderId = 0,
    .quantity = 100,
    .priceInTicks = 550,
    .clientId = 99,
    .side = matching_engine::Side::Buy,
    .operation = matching_engine::OrderOperation::New,
    .type = matching_engine::OrderType::Limit,
    .pad0 = 0
  };

  if (inboundQueue.tryPush(sampleBuyOrder)) {
    std::cout << "[PRODUCER] Successfully pushed aggressive Buy order (Price: 550, Qty: 100)" << std::endl;
  }
  else {
    std::cerr << "[PRODUCER] Failed to stage sample transaction record!" << std::endl;
  }

  matching_engine::OrderRequest sampleSellOrder{
    .clientOrderId = 5002,
    .exchangeOrderId = 0,
    .quantity = 40,
    .priceInTicks = 550, 
    .clientId = 88,
    .side = matching_engine::Side::Sell,
    .operation = matching_engine::OrderOperation::New,
    .type = matching_engine::OrderType::Limit,
    .pad0 = 0
  };

  std::this_thread::sleep_for(std::chrono::milliseconds(50));

  if (inboundQueue.tryPush(sampleSellOrder)) {
    std::cout << "[PRODUCER] Successfully pushed crossing Sell order (Price: 550, Qty: 40)" << std::endl;
  }
  else {
    std::cerr << "[PRODUCER] Failed to stage crossing transaction record!" << std::endl;
  }

  std::this_thread::sleep_for(std::chrono::milliseconds(200));

  std::cout << "[SYSTEM] Initiating clean system shutdown routines..." << std::endl;
  consumerWorker.stop();
  
  std::cout << "[SYSTEM] Engine terminated successfully. Status: Clean Core Return." << std::endl;
  return 0;
}