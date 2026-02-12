#include "allocator/Debug.h"

#include <cstdlib>
#include <iostream>
#include <mutex>
#include <unordered_map>

#if defined(ALLOCATOR_APPLE)
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace allocator {
namespace debug {

#if defined(ALLOCATOR_DEBUG)
static std::mutex g_mutex;
static std::unordered_map<void*, size_t> g_allocations;

void track_alloc(void* ptr, size_t size) {
    if (!ptr) {
        return;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    g_allocations[ptr] = size;
}

void track_free(void* ptr) {
    if (!ptr) {
        return;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    g_allocations.erase(ptr);
}

void report_leaks() {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_allocations.empty()) {
        return;
    }
    size_t total = 0;
    std::cerr << "Leak report: " << g_allocations.size()
              << " allocations" << std::endl;
    for (const auto& entry : g_allocations) {
        std::cerr << " - ptr=" << entry.first
                  << " size=" << entry.second << std::endl;
        total += entry.second;
    }
    std::cerr << "Total leaked bytes: " << total << std::endl;
}

#if defined(ALLOCATOR_APPLE)
struct GuardHeader {
    size_t map_size;
    size_t payload_size;
};

static size_t round_up(size_t value, size_t alignment) {
    return (value + alignment - 1) & ~(alignment - 1);
}

static size_t page_size() {
    static size_t page = 0;
    if (page == 0) {
        page = static_cast<size_t>(::sysconf(_SC_PAGESIZE));
    }
    return page;
}

void* allocate_guarded(size_t size) {
    size_t page = page_size();
    size_t header_size = sizeof(GuardHeader);
    size_t payload_size = size;
    size_t total = header_size + payload_size;
    size_t rounded = round_up(total, page);
    size_t map_size = rounded + 2 * page;

    void* base = ::mmap(nullptr, map_size, PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANON, -1, 0);
    if (base == MAP_FAILED) {
        return nullptr;
    }

    ::mprotect(base, page, PROT_NONE);
    ::mprotect(static_cast<char*>(base) + page + rounded, page, PROT_NONE);

    GuardHeader* header = reinterpret_cast<GuardHeader*>(
        static_cast<char*>(base) + page);
    header->map_size = map_size;
    header->payload_size = payload_size;

    return reinterpret_cast<void*>(
        reinterpret_cast<char*>(header) + header_size);
}

void free_guarded(void* ptr) {
    if (!ptr) {
        return;
    }
    size_t page = page_size();
    GuardHeader* header = reinterpret_cast<GuardHeader*>(
        static_cast<char*>(ptr) - sizeof(GuardHeader));
    void* base = reinterpret_cast<void*>(
        reinterpret_cast<char*>(header) - page);
    ::munmap(base, header->map_size);
}

#else
void* allocate_guarded(size_t size) {
    return std::malloc(size);
}

void free_guarded(void* ptr) {
    std::free(ptr);
}
#endif

#else
void track_alloc(void*, size_t) {}
void track_free(void*) {}
void report_leaks() {}

void* allocate_guarded(size_t size) {
    return std::malloc(size);
}

void free_guarded(void* ptr) {
    std::free(ptr);
}
#endif

} // namespace debug
} // namespace allocator
