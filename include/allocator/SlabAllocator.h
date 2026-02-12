#pragma once

#include <cstddef>
#include <mutex>
#include <vector>

#include "allocator/AllocatorStats.h"

namespace allocator {

class SlabAllocator {
public:
    explicit SlabAllocator(size_t slab_bytes = 64 * 1024);
    ~SlabAllocator();

    void* allocate(size_t size);
    void deallocate(void* ptr);

    AllocatorStatsSnapshot snapshot() const;

private:
    struct SizeClass {
        size_t block_size;
        void* free_list;
        std::vector<void*> slabs;
    };

    struct BlockHeader {
        uint16_t class_index;
        uint16_t flags;
        uint32_t reserved;
        size_t requested;
    };

    enum : uint16_t {
        FLAG_LARGE = 1,
        FLAG_GUARDED = 2
    };

    size_t slab_bytes_;
    std::vector<SizeClass> classes_;
    mutable std::mutex mutex_;
    AllocatorStats stats_;

    size_t choose_class(size_t size) const;
    void* allocate_large(size_t size);
    void free_large(BlockHeader* header);
    void allocate_slab(SizeClass& size_class);
};

} // namespace allocator
