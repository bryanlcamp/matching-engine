# match-engine

An ultra-low latency, L1-cache-optimized financial matching engine core written in modern C++23.

## Architectural Performance Profile
* **Average Latency:** ~138.272 ns (End-to-end processing loop on ARM64 MacBook Air)
* **Median (p50):** 0 ns (Sub-clock tracking boundary)
* **Tail Performance (p99.9):** ~10 μs (OS Kernel Jitter limit)
* **Target Environment Scaling:** Optimized to run within **15ns - 45ns** on bare-metal, tickless x86_64 Linux kernels.

## System Optimizations
* **Zero Hot-Path Allocations:** Bypasses the OS heap entirely via pre-allocated contiguous memory arenas.
* **Intrusive Flat Layouts:** Packed structs align orders to single 64-byte L1 data cache lines to completely prevent pointer-chasing.
* **C++23 Explicit Object Parameters:** Consolidates templates via `this Self&& self` to minimize the binary footprint and maximize L1 Instruction Cache localization.
