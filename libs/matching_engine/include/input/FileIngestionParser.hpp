#pragma once

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <span>
#include <array>
#include "Protocol.hpp"
#include "Platform.hpp" // Assumed to contain your thread pinning helpers

namespace matching_engine {

class FileIngestionParser {
public:
    FileIngestionParser() = default;

    template <typename EngineType>
    void runFileFeed(const std::string& filepath, EngineType& engine) {
        std::ifstream file(filepath);
        if (!file.is_open()) {
            std::cerr << "CRITICAL: Could not open execution data file: " << filepath << "\n";
            return;
        }

        spsc_ring_buffer::platform::pinCurrentThread(2); 

        std::string line;
        std::array<ExecutionReport, 32> burstBuffer{};

        while (std::getline(file, line)) {
            if (line.empty() || line == '#') continue; 

            std::istringstream iss(line);
            char typeChar;
            uint32_t clientId;
            uint64_t clOrdId;
            char sideChar;

            if (!(iss >> typeChar >> clientId >> clOrdId >> sideChar)) continue;

            OrderRequest request{};
            request.clientId = clientId;
            request.clOrdId = clOrdId;
            request.side = (sideChar == 'B') ? Side::Buy : Side::Sell;

            if (typeChar == 'L') {
                uint32_t quantity;
                int32_t price;
                if (iss >> quantity >> price) {
                    request.type = OrderType::Limit;
                    request.quantity = quantity;
                    request.priceTicks = price;
                }
            } else if (typeChar == 'C') {
                uint64_t exchangeId;
                if (iss >> exchangeId) {
                    request.type = OrderType::Cancel;
                    request.exchangeOrderId = exchangeId;
                }
            }

            size_t reportCount = 0;
            std::span<ExecutionReport> reportSpan{burstBuffer.data(), burstBuffer.size()};
            
            engine.processOrder(request, reportSpan, reportCount);

            if (reportCount > 0) {
                for (size_t i = 0; i < reportCount; ++i) {
                    const auto& rep = burstBuffer[i];
                    if (rep.matchId > 0) {
                        std::cout << "[TRADE] Match #" << rep.matchId << " | Qty: " << rep.matchQuantity << "\n";
                    } else {
                        std::cout << "[ACK] Exchange ID: " << rep.exchangeOrderId << "\n";
                    }
                }
            }
        }
    }
};

} // namespace matching_engine