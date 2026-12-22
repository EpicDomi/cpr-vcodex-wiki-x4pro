#pragma once

// What MemoryBudget asks on a board with extra memory; the tests set ESP.largestBlock.
#include <cstddef>
#include <cstdint>

#include "HalStorage.h"

constexpr uint32_t MALLOC_CAP_DEFAULT = 1;
inline size_t heap_caps_get_free_size(uint32_t) { return ESP.getFreeHeap(); }
inline size_t heap_caps_get_largest_free_block(uint32_t) { return ESP.getMaxAllocHeap(); }
