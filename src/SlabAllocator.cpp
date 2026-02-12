#include "allocator/SlabAllocator.h"

#include <algorithm>
#include <cstdlib>
#include <new>

#include "allocator/Debug.h"

namespace allocator {

namespace {
constexpr size_t kAlignment = 16;
constexpr size_t kMaxClassSize = 4096;

static size_t align_up(size_t value, size_t alignment) {
    return (value + alignment - 1) & ~(alignment - 1);
}

static void* aligned_alloc_or_null(size_t alignment, size_t size) {
    void* ptr = nullptr;
#if defined(_POSIX_VERSION)
    if (::posix_memalign(&ptr, alignment, size) != 0) {
        return nullptr;
    }
    return ptr;
#else
    return std::aligned_alloc(alignment, size);
#endif
}

} // namespace

SlabAllocator::SlabAllocator(size_t slab_bytes) : slab_bytes_(slab_bytes) {
    std::vector<size_t> sizes = {16, 32, 64, 128, 256, 512, 1024, 2048, 4096};
    classes_.reserve(sizes.size());
    for (size_t size : sizes) {
        SizeClass cls{};
        cls.block_size = align_up(size + sizeof(BlockHeader), kAlignment);
        cls.free_list = nullptr;
        classes_.push_back(cls);
    }
}

SlabAllocator::~SlabAllocator() {
    for (auto& size_class : classes_) {
        for (void* slab : size_class.slabs) {
            std::free(slab);
        }
        size_class.slabs.clear();
        size_class.free_list = nullptr;
    }
    debug::report_leaks();
}

AllocatorStatsSnapshot SlabAllocator::snapshot() const {
    return stats_.snapshot();
}

size_t SlabAllocator::choose_class(size_t size) const {
    size_t needed = size + sizeof(BlockHeader);
    for (size_t i = 0; i < classes_.size(); ++i) {
        if (classes_[i].block_size >= needed && classes_[i].block_size <= kMaxClassSize) {
            return i;
        }
    }
    return classes_.size();
}

void SlabAllocator::allocate_slab(SizeClass& size_class) {
    size_t block_size = size_class.block_size;
    size_t block_count = slab_bytes_ / block_size;
    if (block_count == 0) {
        block_count = 1;
    }

    size_t slab_bytes = block_size * block_count;
    void* slab = aligned_alloc_or_null(kAlignment, slab_bytes);
    if (!slab) {
        throw std::bad_alloc();
    }

    size_class.slabs.push_back(slab);

    char* cursor = static_cast<char*>(slab);
    for (size_t i = 0; i < block_count; ++i) {
        void* block = cursor + i * block_size;
        void** next_ptr = reinterpret_cast<void**>(
            static_cast<char*>(block) + sizeof(BlockHeader));
        *next_ptr = size_class.free_list;
        size_class.free_list = block;
    }
}

void* SlabAllocator::allocate_large(size_t size) {
    size_t total = size + sizeof(BlockHeader);
    void* memory = nullptr;
#if defined(ALLOCATOR_DEBUG)
    memory = debug::allocate_guarded(total);
    if (memory) {
        BlockHeader* header = reinterpret_cast<BlockHeader*>(memory);
        header->class_index = static_cast<uint16_t>(classes_.size());
        header->flags = FLAG_LARGE | FLAG_GUARDED;
        header->reserved = 0;
        header->requested = size;
        void* user_ptr = static_cast<char*>(memory) + sizeof(BlockHeader);
        debug::track_alloc(user_ptr, size);
        stats_.record_alloc(size);
        return user_ptr;
    }
#endif
    memory = std::malloc(total);
    if (!memory) {
        throw std::bad_alloc();
    }
    BlockHeader* header = reinterpret_cast<BlockHeader*>(memory);
    header->class_index = static_cast<uint16_t>(classes_.size());
    header->flags = FLAG_LARGE;
    header->reserved = 0;
    header->requested = size;
    void* user_ptr = static_cast<char*>(memory) + sizeof(BlockHeader);
    debug::track_alloc(user_ptr, size);
    stats_.record_alloc(size);
    return user_ptr;
}

void SlabAllocator::free_large(BlockHeader* header) {
    void* block = reinterpret_cast<void*>(header);
    void* user_ptr = reinterpret_cast<void*>(
        reinterpret_cast<char*>(block) + sizeof(BlockHeader));
    debug::track_free(user_ptr);
    stats_.record_free(header->requested);
    if (header->flags & FLAG_GUARDED) {
        debug::free_guarded(block);
    } else {
        std::free(block);
    }
}

void* SlabAllocator::allocate(size_t size) {
    if (size == 0) {
        return nullptr;
    }

    size_t class_index = choose_class(size);
    if (class_index >= classes_.size()) {
        std::lock_guard<std::mutex> lock(mutex_);
        return allocate_large(size);
    }

    std::lock_guard<std::mutex> lock(mutex_);
    SizeClass& size_class = classes_[class_index];
    if (!size_class.free_list) {
        allocate_slab(size_class);
    }

    void* block = size_class.free_list;
    void** next_ptr = reinterpret_cast<void**>(
        static_cast<char*>(block) + sizeof(BlockHeader));
    size_class.free_list = *next_ptr;

    BlockHeader* header = reinterpret_cast<BlockHeader*>(block);
    header->class_index = static_cast<uint16_t>(class_index);
    header->flags = 0;
    header->reserved = 0;
    header->requested = size;

    void* user_ptr = static_cast<char*>(block) + sizeof(BlockHeader);
    debug::track_alloc(user_ptr, size);
    stats_.record_alloc(size);
    return user_ptr;
}

void SlabAllocator::deallocate(void* ptr) {
    if (!ptr) {
        return;
    }
    BlockHeader* header = reinterpret_cast<BlockHeader*>(
        static_cast<char*>(ptr) - sizeof(BlockHeader));

    if (header->flags & FLAG_LARGE) {
        std::lock_guard<std::mutex> lock(mutex_);
        free_large(header);
        return;
    }

    size_t class_index = header->class_index;
    if (class_index >= classes_.size()) {
        return;
    }

    debug::track_free(ptr);
    stats_.record_free(header->requested);

    std::lock_guard<std::mutex> lock(mutex_);
    SizeClass& size_class = classes_[class_index];
    void* block = reinterpret_cast<void*>(header);
    void** next_ptr = reinterpret_cast<void**>(
        static_cast<char*>(block) + sizeof(BlockHeader));
    *next_ptr = size_class.free_list;
    size_class.free_list = block;
}

} // namespace allocator
