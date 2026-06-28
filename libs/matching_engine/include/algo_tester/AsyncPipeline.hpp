#pragma once

#include <thread>
#include <stop_token>
#include <span>
#include <array>
#include "Protocol.hpp"
#include "MatchingEngine.hpp"
#include "MulticastPublisher.hpp"
#include "Platform.hpp"

// Forward declaration of your custom SPSC ring buffer template
namespace spsc_ring_buffer {
    template <typename T, size_t Capacity> class SpScRingBuffer;
}

namespace matching_engine {

template <size_t InboundCapacity = 4096, size_t OutboundCapacity = 4096>
class AsyncPipeline {
private:
    // Core state machines
    MatchingEngine<100000, 4096> _engine;
    MulticastPublisher _publisher;

    // Fixed structural background processing workers
    std::jthread _publisherWorker;

    // Clean compile-time validation check for our stack frame buffer allocations
    static constexpr size_t maxBurstSize = 32;

public:
    AsyncPipeline() = default;

    ~AsyncPipeline() noexcept {
        stop();
    }

    // Stop copying and moving to preserve thread handles safely
    AsyncPipeline(const AsyncPipeline&) = delete;
    AsyncPipeline& operator=(const AsyncPipeline&) = delete;

    /**
     * @brief Boots up the decoupled background network infrastructure workers.
     */
    bool start(const std::string& multicastIp, uint16_t port, 
               spsc_ring_buffer::SpScRingBuffer<ExecutionReport, OutboundCapacity>& outQueue) noexcept {
        
        if (!_publisher.init(multicastIp, port)) [[unlikely]] {
            return false;
        }

        // Spawn a modern cooperative jthread to drain the engine events out over loopback
        _publisherWorker = std::jthread([this, &outQueue](std::stop_token stopToken) noexcept {
            // Pin the network loop away from the ingestion / matching thread core
            platform::pinCurrentThread(4);

            ExecutionReport report{};
            while (!stopToken.stop_requested()) [[likely]] {
                if (outQueue.tryPop(report)) {
                    _publisher.broadcastReport(report);
                } else {
                    // Fall back to your high-utility software spin hint if empty
                    platform::cpuPause();
                }
            }
        });

        return true;
    }

    /**
     * @brief Halts background workers gracefully.
     */
    void stop() noexcept {
        if (_publisherWorker.joinable()) {
            _publisherWorker.request_stop();
            _publisherWorker.join();
        }
    }

    /**
     * @brief Hot-path entry point intended to be invoked by your file ingestion reader.
     * @note Executed strictly inside the main execution thread context (e.g., Core 2).
     */
    inline void handleIncomingRequest(const OrderRequest& request, 
                                      spsc_ring_buffer::SpScRingBuffer<ExecutionReport, OutboundCapacity>& outQueue) noexcept {
        std::array<ExecutionReport, maxBurstSize> localStackBuffer{};
        size_t reportCount = 0;
        
        std::span<ExecutionReport> reportSpan{localStackBuffer.data(), localStackBuffer.size()};

        // 1. Process matching invariants inside the core engine state machine
        _engine.processOrder(request, reportSpan, reportCount);

        // 2. Push any produced match/ack logs into the thread boundary instantly
        if (reportCount > 0) [[unlikely]] {
            for (size_t i = 0; i < reportCount; ++i) {
                // Spin-wait if the outbound network queue experiences short bursts of congestion
                while (!outQueue.tryPush(localStackBuffer[i])) {
                    platform::cpuPause();
                }
            }
        }
    }

    /**
     * @brief Direct pass-through inspection method for unit testing structures.
     */
    [[nodiscard]] inline auto* inspectOrderState(uint64_t exchangeOrderId) noexcept {
        return _engine.inspectOrder(exchangeOrderId);
    }
};

} // namespace matching_engine