#pragma once

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#include <cstdint>
#include <iostream>
#include <string>
#include "Protocol.hpp"
#include "Platform.hpp"

namespace matching_engine {

class MulticastReceiver {
private:
    int _socketFd{-1};

public:
    MulticastReceiver() = default;

    ~MulticastReceiver() noexcept {
        if (_socketFd != -1) {
            ::close(_socketFd);
        }
    }

    /**
     * @brief Creates a non-blocking, busy-polling loopback multicast listener.
     */
    bool init(const std::string& multicastIp, uint16_t port) noexcept {
        _socketFd = ::socket(AF_INET, SOCK_DGRAM, 0);
        if (_socketFd < 0) [[unlikely]] return false;

        // Allow multiple local processes to bind to this exact same port
        int reuse = 1;
        if (::setsockopt(_socketFd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0) [[unlikely]] return false;

        sockaddr_in localAddr{};
        localAddr.sin_family = AF_INET;
        localAddr.sin_addr.s_addr = INADDR_ANY; // Bind to all interfaces to catch loopback
        localAddr.sin_port = htons(port);

        if (::bind(_socketFd, reinterpret_cast<const sockaddr*>(&localAddr), sizeof(localAddr)) < 0) [[unlikely]] {
            std::cerr << "CRITICAL: Receiver bind failed\n";
            return false;
        }

        // --- CRITICAL STEP 1: Join the Multicast Group over Loopback ---
        ip_mreq mreq{};
        mreq.imr_multiaddr.s_addr = ::inet_addr(multicastIp.c_str());
        mreq.imr_interface.s_addr = ::inet_addr("127.0.0.1"); // Target loopback explicitly
        if (::setsockopt(_socketFd, IPPROTO_IP, IP_ADD_MEMBERSHIP, &mreq, sizeof(mreq)) < 0) [[unlikely]] {
            std::cerr << "CRITICAL: IP_ADD_MEMBERSHIP failed\n";
            return false;
        }

        // --- CRITICAL STEP 2: Force O_NONBLOCK for Tight Polling Loops ---
        int flags = ::fcntl(_socketFd, F_GETFL, 0);
        if (flags == -1) return false;
        if (::fcntl(_socketFd, F_SETFL, flags | O_NONBLOCK) == -1) return false;

        // --- CRITICAL STEP 3: Linux-Specific Software Busy Poll Optimization ---
        #if defined(__linux__)
        int pollMicroseconds = 50; // Force kernel socket layer to spin-wait for 50us before sleeping
        ::setsockopt(_socketFd, SOL_SOCKET, SO_BUSY_POLL, &pollMicroseconds, sizeof(pollMicroseconds));
        #endif

        return true;
    }

    /**
     * @brief Non-blocking check for incoming execution messages over the wire.
     * @returns true if a message was populated, false if the socket buffer was empty.
     */
    [[nodiscard]] inline bool receiveReport(ExecutionReport& outReport) noexcept {
        ssize_t bytesRead = ::recv(_socketFd, &outReport, sizeof(ExecutionReport), 0);
        
        if (bytesRead == sizeof(ExecutionReport)) [[likely]] {
            return true;
        }
        
        // socket empty (EWOULDBLOCK / EAGAIN) or corrupted partial frame size read
        return false;
    }
};

} // namespace matching_engine