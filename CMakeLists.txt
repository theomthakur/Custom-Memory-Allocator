cmake_minimum_required(VERSION 3.20)
project(custom_allocator CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(ENABLE_ALLOCATOR_DEBUG "Enable leak tracking and guard pages" ON)

add_library(allocator_lib
    src/SlabAllocator.cpp
    src/ArenaAllocator.cpp
    src/Debug.cpp
)

target_include_directories(allocator_lib PUBLIC include)

target_compile_definitions(allocator_lib PUBLIC
    $<$<BOOL:${ENABLE_ALLOCATOR_DEBUG}>:ALLOCATOR_DEBUG>
)

if(APPLE)
    target_compile_definitions(allocator_lib PUBLIC ALLOCATOR_APPLE)
endif()

add_executable(allocator_bench src/main.cpp)

target_link_libraries(allocator_bench PRIVATE allocator_lib)

enable_testing()

add_executable(allocator_tests tests/AllocatorTests.cpp)
target_link_libraries(allocator_tests PRIVATE allocator_lib)

add_test(NAME allocator_tests COMMAND allocator_tests)
