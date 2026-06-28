/ Simulated Algo Strategy Thread Flow
void runAlgoStrategyLoop(std::stop_token stopToken) {
    using namespace matching_engine;
    
    ClientAlgoSimulator algo;
    if (!algo.connectToGateway("127.0.0.1", 8080)) return;

    // Send a resting Buy order
    uint64_t targetId = algo.sendLimitOrder(Side::Buy, 10, 100);
    std::cout << "[ALGO] Sent Limit Order: ClOrdId " << targetId << "\n";

    ExecutionReport report{};
    while (!stopToken.stop_requested()) {
        if (algo.pollExecutionReports(report)) {
            if (report.matchId == 0) {
                std::cout << "[ALGO] Received Ack! Exchange Assigned ID: " << report.exchangeOrderId << "\n";
                
                // Example Strategy Action: Cancel it immediately using our new O(1) key
                algo.sendCancelOrder(report.exchangeOrderId, Side::Buy);
            } else {
                std::cout << "[ALGO] Fill Alert! Matched Qty: " << report.matchQuantity << " @ " << report.matchPrice << "\n";
            }
        } else {
            spsc_ring_buffer::platform::cpuPause();
        }
    }
}