#include "allocator/ArenaAllocator.h"

#include <algorithm>
#include <cstdlib>
#include <new>

#include "allocator/Debug.h"

namespace allocator {

namespace {
constexpr size_t kAlignment = 16;

static size_t align_up(size_t value, size_t alignment) {
    return (value + alignment - 1) & ~(alignment - 1);
}

} // namespace

ArenaAllocator::ArenaAllocator(size_t block_bytes)
    : block_bytes_(block_bytes), head_(nullptr) {}

ArenaAllocator::~ArenaAllocator() {
    reset();
}

AllocatorStatsSnapshot ArenaAllocator::snapshot() const {
    return stats_.snapshot();
}

ArenaAllocator::ArenaBlock* ArenaAllocator::allocate_block(size_t min_bytes) {
    size_t capacity = std::max(block_bytes_, min_bytes);
    ArenaBlock* block = new ArenaBlock();
    block->data = static_cast<char*>(std::malloc(capacity));
    if (!block->data) {
        delete block;
        throw std::bad_alloc();
    }
    block->capacity = capacity;
    block->offset = 0;
    block->next = nullptr;
    return block;
}

void* ArenaAllocator::allocate(size_t size) {
    if (size == 0) {
        return nullptr;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    size_t aligned = align_up(size, kAlignment);

    if (!head_ || head_->offset + aligned > head_->capacity) {
        ArenaBlock* new_block = allocate_block(aligned);
        new_block->next = head_;
        head_ = new_block;
    }

    void* ptr = head_->data + head_->offset;
    head_->offset += aligned;

    debug::track_alloc(ptr, size);
#if defined(ALLOCATOR_DEBUG)
    debug_entries_.push_back({ptr, size});
#endif
    stats_.record_alloc(size);
    return ptr;
}

void ArenaAllocator::reset() {
    std::lock_guard<std::mutex> lock(mutex_);
#if defined(ALLOCATOR_DEBUG)
    for (const auto& entry : debug_entries_) {
        debug::track_free(entry.ptr);
    }
    debug_entries_.clear();
#endif
    stats_.record_reset();
    ArenaBlock* block = head_;
    while (block) {
        ArenaBlock* next = block->next;
        std::free(block->data);
        delete block;
        block = next;
    }
    head_ = nullptr;
}

} // namespace allocator
