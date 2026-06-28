#pragma once

#include <array>
#include <cstdint>
#include <limits>
#include <bit>
#include <new>
#include "Protocol.hpp"

namespace matching_engine {

#ifdef __cpp_lib_hardware_interference_size
  using std::hardware_destructive_interference_size;
#else
  constexpr size_t hardware_destructive_interference_size = 64; // Fallback baseline on x86 platforms
#endif

/**
 * @brief High-density book memory allocation matrix layout.
 * @tparam MaxPriceLevels Bounds constraint. Enforces power-of-two size configurations for branchless masking.
 */
template <size_t MaxPriceLevels = 4096>
class PriceBook {
  static_assert(std::has_single_bit(MaxPriceLevels), "MaxPriceLevels depth layout size must be an exact power of 2");

public:
  static constexpr uint32_t invalidIndex      = std::numeric_limits<uint32_t>::max();
  static constexpr size_t   bitmaskWordsCount = MaxPriceLevels / 64;
  static constexpr size_t   indexMask         = MaxPriceLevels - 1;

  /**
   * @brief Tracking structures capturing properties at a singular exact price point coordinate.
   */
  struct alignas(16) PriceLevel {
    uint32_t headOrderIndex{invalidIndex}; // Index pointing to oldest resting order slot (Next to trade).
    uint32_t tailOrderIndex{invalidIndex}; // Index pointing to newest resting order slot (Appends here).
    uint32_t totalLayerVolume{0};          // Aggregate working size across this specific price tier.
    uint32_t orderCount{0};                // Counter tracking active layer counts at this price step.
  };

  // Arrays aligned to architecture cache line limits to guard against destructive false sharing.
  alignas(hardware_destructive_interference_size) std::array<PriceLevel, MaxPriceLevels> bidPriceLevels{};
  alignas(hardware_destructive_interference_size) std::array<PriceLevel, MaxPriceLevels> askPriceLevels{};
  
  alignas(hardware_destructive_interference_size) std::array<uint64_t, bitmaskWordsCount> bidBitmaskWords{};
  alignas(hardware_destructive_interference_size) std::array<uint64_t, bitmaskWordsCount> askBitmaskWords{};

  /**
   * @brief Activates a single price tracking state bit inside the flat index registers.
   */
  [[gnu::always_inline]] inline void setPriceBit(std::array<uint64_t, bitmaskWordsCount>& mask, size_t priceTicks) noexcept {
    const size_t safeTicks = priceTicks & indexMask; 
    mask[safeTicks >> 6] |= (1ULL << (safeTicks & 0x3F));
  }

  /**
   * @brief Deactivates a single price tracking state bit inside the flat index registers.
   */
  [[gnu::always_inline]] inline void clearPriceBit(std::array<uint64_t, bitmaskWordsCount>& mask, size_t priceTicks) noexcept {
    const size_t safeTicks = priceTicks & indexMask;
    mask[safeTicks >> 6] &= ~(1ULL << (safeTicks & 0x3F));
  }

  /**
   * @brief Locates the best available active pricing coordinate via hardware-native bit scanning.
   * @tparam IsBid true to scan for highest bid, false to scan for lowest ask.
   * @return Array coordinate index index, or MaxPriceLevels if the target book side is empty.
   */
  template <bool IsBid>
  [[nodiscard]] [[gnu::always_inline]] inline size_t getBestPriceIndex() const noexcept {
    const auto& mask = IsBid ? bidBitmaskWords : askBitmaskWords;

    if constexpr (IsBid) {
      // Scan backwards from highest word block down to zero to locate the highest premium active bid
      for (ptrdiff_t i = static_cast<ptrdiff_t>(bitmaskWordsCount) - 1; i >= 0; --i) {
        if (mask[i] != 0) {
          // Standard C++23 std::countl_zero translates down to fast native hardware instructions
          return (static_cast<size_t>(i) << 6) + (63 - std::countl_zero(mask[i]));
        }
      }
    }
    else {
      // Scan forwards from lowest word block up to max to locate the lowest premium active ask
      for (size_t i = 0; i < bitmaskWordsCount; ++i) {
        if (mask[i] != 0) {
          // Standard C++23 std::countr_zero translates down to fast native hardware instructions
          return (i << 6) + std::countr_zero(mask[i]);
        }
      }
    }
    return MaxPriceLevels; 
  }
};
} // namespace matching_engine