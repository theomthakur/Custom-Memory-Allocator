#include <cassert>
#include <iostream>
#include <vector>

#include "allocator/ArenaAllocator.h"
#include "allocator/SlabAllocator.h"

static void test_slab_basic() {
    allocator::SlabAllocator slab;
    void* a = slab.allocate(32);
    void* b = slab.allocate(128);
    void* c = slab.allocate(4000);

    slab.deallocate(a);
    slab.deallocate(b);
    slab.deallocate(c);

    allocator::AllocatorStatsSnapshot stats = slab.snapshot();
    assert(stats.allocation_count == 3);
    assert(stats.current_in_use == 0);
}

static void test_arena_reset() {
    allocator::ArenaAllocator arena(1024);
    std::vector<void*> ptrs;
    for (int i = 0; i < 10; ++i) {
        ptrs.push_back(arena.allocate(64));
    }
    (void)ptrs;

    allocator::AllocatorStatsSnapshot stats_before = arena.snapshot();
    assert(stats_before.allocation_count == 10);
    assert(stats_before.current_in_use > 0);

    arena.reset();

    allocator::AllocatorStatsSnapshot stats_after = arena.snapshot();
    assert(stats_after.current_in_use == 0);
}

int main() {
    test_slab_basic();
    test_arena_reset();

    std::cout << "All tests passed." << std::endl;
    return 0;
}
