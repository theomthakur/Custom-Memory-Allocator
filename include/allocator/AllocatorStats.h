#pragma once

#include <atomic>
#include <cstddef>

namespace allocator {

struct AllocatorStatsSnapshot {
    size_t total_allocated;
    size_t total_freed;
    size_t current_in_use;
    size_t peak_in_use;
    size_t allocation_count;
};

struct AllocatorStats {
    std::atomic<size_t> total_allocated{0};
    std::atomic<size_t> total_freed{0};
    std::atomic<size_t> current_in_use{0};
    std::atomic<size_t> peak_in_use{0};
    std::atomic<size_t> allocation_count{0};

    void record_alloc(size_t size) {
        total_allocated.fetch_add(size, std::memory_order_relaxed);
        current_in_use.fetch_add(size, std::memory_order_relaxed);
        allocation_count.fetch_add(1, std::memory_order_relaxed);
        size_t current = current_in_use.load(std::memory_order_relaxed);
        size_t peak = peak_in_use.load(std::memory_order_relaxed);
        while (current > peak &&
               !peak_in_use.compare_exchange_weak(peak, current,
                                                  std::memory_order_relaxed)) {
        }
    }

    void record_free(size_t size) {
        total_freed.fetch_add(size, std::memory_order_relaxed);
        current_in_use.fetch_sub(size, std::memory_order_relaxed);
    }

    void record_reset() {
        size_t current = current_in_use.exchange(0, std::memory_order_relaxed);
        total_freed.fetch_add(current, std::memory_order_relaxed);
    }

    AllocatorStatsSnapshot snapshot() const {
        return {
            total_allocated.load(std::memory_order_relaxed),
            total_freed.load(std::memory_order_relaxed),
            current_in_use.load(std::memory_order_relaxed),
            peak_in_use.load(std::memory_order_relaxed),
            allocation_count.load(std::memory_order_relaxed)
        };
    }
};

} // namespace allocator
