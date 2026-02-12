#pragma once

#include <cstddef>
#include <mutex>
#include <vector>

#include "allocator/AllocatorStats.h"

namespace allocator {

class ArenaAllocator {
public:
    explicit ArenaAllocator(size_t block_bytes = 1 << 20);
    ~ArenaAllocator();

    void* allocate(size_t size);
    void reset();

    AllocatorStatsSnapshot snapshot() const;

private:
    struct ArenaBlock {
        char* data;
        size_t capacity;
        size_t offset;
        ArenaBlock* next;
    };

    size_t block_bytes_;
    ArenaBlock* head_;
    mutable std::mutex mutex_;
    AllocatorStats stats_;
#if defined(ALLOCATOR_DEBUG)
    struct DebugEntry {
        void* ptr;
        size_t size;
    };
    std::vector<DebugEntry> debug_entries_;
#endif

    ArenaBlock* allocate_block(size_t min_bytes);
};

} // namespace allocator
