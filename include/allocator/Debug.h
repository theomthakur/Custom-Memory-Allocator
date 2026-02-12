#pragma once

#include <cstddef>

namespace allocator {
namespace debug {

void track_alloc(void* ptr, size_t size);
void track_free(void* ptr);
void report_leaks();

void* allocate_guarded(size_t size);
void free_guarded(void* ptr);

} // namespace debug
} // namespace allocator
