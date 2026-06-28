#pragma once 

#include <cstdint>
#include <concepts>
#include <limits>

namespace matching_engine {

enum class Side : uint8_t {  
  Buy  = 1,  
  Sell = 2  
};

enum class OrderOperation : uint8_t {  
  New    = 0,  
  Cancel = 1,  
  Modify = 2   
};

enum class OrderType : uint8_t {  
  Limit  = 0,  
  Stop   = 1   
};

struct alignas(8) OrderRequest {  
  uint64_t       clientOrderId;    
  uint64_t       exchangeOrderId;  
  uint32_t       quantity;         
  int32_t        priceInTicks;     
  uint32_t       clientId;         
  Side           side;             
  OrderOperation operation;        
  OrderType      type;             
  uint8_t        pad0{0};          
};

struct alignas(8) ExecutionReport {
  uint64_t clientOrderId;      
  uint64_t exchangeOrderId;    
  uint64_t matchId;            
  uint32_t matchQuantity;      
  int32_t  matchPriceInTicks;  
  uint32_t clientId;           
  bool     isFullyFilled;      
  uint8_t  pad0[3]{0, 0, 0};   // Fixed: Correctly declared as an array to avoid scalar defects
};

struct alignas(32) BookNode {  
  static constexpr uint32_t invalidIndex = 0x7FFFFFFF; 
  static constexpr uint32_t flagMask     = 0x80000000; 

  uint64_t clientOrderId{0};       
  uint32_t quantity{0};            
  uint32_t filledQty{0};           
  int32_t  priceInTicks{0};        
  uint32_t clientId{0};            
  uint32_t nextIdxWithFlag{invalidIndex | flagMask}; 
  uint32_t prevIdx{invalidIndex};  

  [[nodiscard]] [[gnu::always_inline]] inline bool isActive() const noexcept {
    return (nextIdxWithFlag & flagMask) != 0;
  }

  [[gnu::always_inline]] inline void setActive(bool active) noexcept {
    if (active) {
      nextIdxWithFlag |= flagMask;
    }
    else {
      nextIdxWithFlag &= ~flagMask;
    }
  }

  [[nodiscard]] [[gnu::always_inline]] inline uint32_t getNextIndex() const noexcept {
    return nextIdxWithFlag & ~flagMask;
  }

  [[gnu::always_inline]] inline void setNextIndex(uint32_t index) noexcept {
    nextIdxWithFlag = (nextIdxWithFlag & flagMask) | (index & ~flagMask);
  }
}; // BookNode

static_assert(sizeof(BookNode) == 32, 
  "BookNode layout error: Size must be exactly 32 bytes for L1 cache lines.");
} // namespace matching_engine