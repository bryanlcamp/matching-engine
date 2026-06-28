#pragma once

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cstdint>
#include <iostream>
#include <string>
#include "Protocol.hpp"
#include "Platform.hpp"

namespace matching_engine {

  // Managed within a separate background std::jthread
void runNetworkPublisherLoop(auto& spscOutboundQueue, std::stop_token stopToken) {
    // Pin this network task away from the core matching engine core thread
    matching_engine::platform::pinCurrentThread(4);

    matching_engine::MulticastPublisher publisher;
    if (!publisher.init("224.0.0.1", 5555)) return;

    matching_engine::ExecutionReport report{};

    while (!stopToken.stop_requested()) {
        // Continuously pop matched events from the engine out-queue
        if (spscOutboundQueue.tryPop(report)) {
            publisher.broadcastReport(report);
        } else {
            // Keep the thread active using a low-overhead platform pause hint
            matching_engine::platform::cpuPause();
        }
    }
}

class MulticastPublisher {
private:
    int _socketFd{-1};
    sockaddr_in _groupAddr{};

public:
    MulticastPublisher() = default;

    ~MulticastPublisher() noexcept {
        if (_socketFd != -1) {
            ::close(_socketFd);
        }
    }

    /**
     * @brief Establishes a non-blocking UDP multicast loopback socket wrapper.
     * @param multicastIp Standard Class D address (e.g., "224.0.0.1")
     * @param port Target loopback port identifier
     */
    bool init(const std::string& multicastIp, uint16_t port) noexcept {
        _socketFd = ::socket(AF_INET, SOCK_DGRAM, 0); // Standard UDP Socket
        if (_socketFd < 0) [[unlikely]] {
            std::cerr << "CRITICAL: Failed to create publisher socket\n";
            return false;
        }

        // --- CRITICAL STEP 1: Route explicitly through the Loopback Interface ---
        in_addr localInterface{};
        localInterface.s_addr = ::inet_addr("127.0.0.1");
        if (::setsockopt(_socketFd, IPPROTO_IP, IP_MULTICAST_IF, &localInterface, sizeof(localInterface)) < 0) [[unlikely]] {
            std::cerr << "CRITICAL: Failed to bind multicast interface to loopback\n";
            return false;
        }

        // --- CRITICAL STEP 2: Explicitly force local loopback packet replication ---
        unsigned char loopOption = 1; // 1 = Enable local looping back
        if (::setsockopt(_socketFd, IPPROTO_IP, IP_MULTICAST_LOOP, &loopOption, sizeof(loopOption)) < 0) [[unlikely]] {
            std::cerr << "CRITICAL: Failed to set IP_MULTICAST_LOOP\n";
            return false;
        }

        // Set up the destination multicast address struct
        _groupAddr.sin_family = AF_INET;
        _groupAddr.sin_addr.s_addr = ::inet_addr(multicastIp.c_str());
        _groupAddr.sin_port = htons(port);

        return true;
    }

    /**
     * @brief Pushes a flat message layout out across the configured network interface boundary.
     * @note Executed strictly outside the core matching thread context.
     */
    inline void broadcastReport(const ExecutionReport& report) noexcept {
        // Flat serialization: Broadcasting the raw data frame directly across the wire
        ::sendto(_socketFd, &report, sizeof(ExecutionReport), 0,
                 reinterpret_cast<const sockaddr*>(&_groupAddr), sizeof(_groupAddr));
    }
};

} // namespace matching_engine