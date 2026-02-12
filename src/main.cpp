#include <chrono>
#include <cstdint>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <vector>
#include <algorithm>

#include "allocator/ArenaAllocator.h"
#include "allocator/SlabAllocator.h"

namespace {

struct Result {
    std::string label;
    double seconds;
    size_t operations;
    bool has_latency;
    double p50_us;
    double p95_us;
    double p99_us;
};

enum class Pattern {
    Sequential,
    Random
};

static double to_us(int64_t ns) {
    return static_cast<double>(ns) / 1000.0;
}

static double percentile_us(std::vector<int64_t>& values, double p) {
    if (values.empty()) {
        return 0.0;
    }
    std::sort(values.begin(), values.end());
    double idx = p * static_cast<double>(values.size() - 1);
    size_t index = static_cast<size_t>(idx + 0.5);
    if (index >= values.size()) {
        index = values.size() - 1;
    }
    return to_us(values[index]);
}

static Result make_result(const std::string& label,
                          std::chrono::duration<double> elapsed,
                          std::vector<int64_t> latencies) {
    Result result{};
    result.label = label;
    result.seconds = elapsed.count();
    result.operations = latencies.size();
    result.has_latency = !latencies.empty();
    if (result.has_latency) {
        result.p50_us = percentile_us(latencies, 0.50);
        result.p95_us = percentile_us(latencies, 0.95);
        result.p99_us = percentile_us(latencies, 0.99);
    }
    return result;
}

static Result bench_new_delete_seq(size_t ops, const std::vector<size_t>& sizes) {
    std::vector<void*> ptrs;
    ptrs.reserve(ops);
    std::vector<int64_t> latencies;
    latencies.reserve(ops * 2);

    auto start = std::chrono::steady_clock::now();
    for (size_t i = 0; i < ops; ++i) {
        size_t size = sizes[i % sizes.size()];
        auto op_start = std::chrono::steady_clock::now();
        void* p = ::operator new(size);
        auto op_end = std::chrono::steady_clock::now();
        latencies.push_back(
            std::chrono::duration_cast<std::chrono::nanoseconds>(op_end - op_start)
                .count());
        ptrs.push_back(p);
    }
    for (void* p : ptrs) {
        auto op_start = std::chrono::steady_clock::now();
        ::operator delete(p);
        auto op_end = std::chrono::steady_clock::now();
        latencies.push_back(
            std::chrono::duration_cast<std::chrono::nanoseconds>(op_end - op_start)
                .count());
    }
    auto end = std::chrono::steady_clock::now();

    std::chrono::duration<double> elapsed = end - start;
    return make_result("new/delete", elapsed, std::move(latencies));
}

static Result bench_slab_seq(size_t ops, const std::vector<size_t>& sizes) {
    allocator::SlabAllocator slab;
    std::vector<void*> ptrs;
    ptrs.reserve(ops);
    std::vector<int64_t> latencies;
    latencies.reserve(ops * 2);

    auto start = std::chrono::steady_clock::now();
    for (size_t i = 0; i < ops; ++i) {
        size_t size = sizes[i % sizes.size()];
        auto op_start = std::chrono::steady_clock::now();
        void* p = slab.allocate(size);
        auto op_end = std::chrono::steady_clock::now();
        latencies.push_back(
            std::chrono::duration_cast<std::chrono::nanoseconds>(op_end - op_start)
                .count());
        ptrs.push_back(p);
    }
    for (void* p : ptrs) {
        auto op_start = std::chrono::steady_clock::now();
        slab.deallocate(p);
        auto op_end = std::chrono::steady_clock::now();
        latencies.push_back(
            std::chrono::duration_cast<std::chrono::nanoseconds>(op_end - op_start)
                .count());
    }
    auto end = std::chrono::steady_clock::now();

    std::chrono::duration<double> elapsed = end - start;
    return make_result("slab", elapsed, std::move(latencies));
}

static Result bench_arena_seq(size_t ops, const std::vector<size_t>& sizes) {
    allocator::ArenaAllocator arena;
    std::vector<int64_t> latencies;
    latencies.reserve(ops + 1);

    auto start = std::chrono::steady_clock::now();
    for (size_t i = 0; i < ops; ++i) {
        size_t size = sizes[i % sizes.size()];
        auto op_start = std::chrono::steady_clock::now();
        (void)arena.allocate(size);
        auto op_end = std::chrono::steady_clock::now();
        latencies.push_back(
            std::chrono::duration_cast<std::chrono::nanoseconds>(op_end - op_start)
                .count());
    }
    auto reset_start = std::chrono::steady_clock::now();
    arena.reset();
    auto reset_end = std::chrono::steady_clock::now();
    latencies.push_back(
        std::chrono::duration_cast<std::chrono::nanoseconds>(reset_end - reset_start)
            .count());
    auto end = std::chrono::steady_clock::now();

    std::chrono::duration<double> elapsed = end - start;
    return make_result("arena", elapsed, std::move(latencies));
}

static Result bench_new_delete_random(size_t ops,
                                      const std::vector<size_t>& sizes,
                                      size_t max_live,
                                      uint32_t seed) {
    std::vector<void*> live;
    live.reserve(max_live);
    std::vector<int64_t> latencies;
    latencies.reserve(ops);

    std::mt19937 rng(seed);
    std::uniform_int_distribution<size_t> size_dist(0, sizes.size() - 1);
    std::uniform_int_distribution<int> coin(0, 1);

    auto start = std::chrono::steady_clock::now();
    for (size_t i = 0; i < ops; ++i) {
        bool do_alloc = live.empty() ||
                        (live.size() < max_live && coin(rng) == 0);
        if (do_alloc) {
            size_t size = sizes[size_dist(rng)];
            auto op_start = std::chrono::steady_clock::now();
            void* p = ::operator new(size);
            auto op_end = std::chrono::steady_clock::now();
            latencies.push_back(
                std::chrono::duration_cast<std::chrono::nanoseconds>(op_end - op_start)
                    .count());
            live.push_back(p);
        } else {
            size_t idx = rng() % live.size();
            void* p = live[idx];
            live[idx] = live.back();
            live.pop_back();
            auto op_start = std::chrono::steady_clock::now();
            ::operator delete(p);
            auto op_end = std::chrono::steady_clock::now();
            latencies.push_back(
                std::chrono::duration_cast<std::chrono::nanoseconds>(op_end - op_start)
                    .count());
        }
    }
    for (void* p : live) {
        ::operator delete(p);
    }
    auto end = std::chrono::steady_clock::now();

    std::chrono::duration<double> elapsed = end - start;
    return make_result("new/delete", elapsed, std::move(latencies));
}

static Result bench_slab_random(size_t ops,
                                const std::vector<size_t>& sizes,
                                size_t max_live,
                                uint32_t seed) {
    allocator::SlabAllocator slab;
    std::vector<void*> live;
    live.reserve(max_live);
    std::vector<int64_t> latencies;
    latencies.reserve(ops);

    std::mt19937 rng(seed);
    std::uniform_int_distribution<size_t> size_dist(0, sizes.size() - 1);
    std::uniform_int_distribution<int> coin(0, 1);

    auto start = std::chrono::steady_clock::now();
    for (size_t i = 0; i < ops; ++i) {
        bool do_alloc = live.empty() ||
                        (live.size() < max_live && coin(rng) == 0);
        if (do_alloc) {
            size_t size = sizes[size_dist(rng)];
            auto op_start = std::chrono::steady_clock::now();
            void* p = slab.allocate(size);
            auto op_end = std::chrono::steady_clock::now();
            latencies.push_back(
                std::chrono::duration_cast<std::chrono::nanoseconds>(op_end - op_start)
                    .count());
            live.push_back(p);
        } else {
            size_t idx = rng() % live.size();
            void* p = live[idx];
            live[idx] = live.back();
            live.pop_back();
            auto op_start = std::chrono::steady_clock::now();
            slab.deallocate(p);
            auto op_end = std::chrono::steady_clock::now();
            latencies.push_back(
                std::chrono::duration_cast<std::chrono::nanoseconds>(op_end - op_start)
                    .count());
        }
    }
    for (void* p : live) {
        slab.deallocate(p);
    }
    auto end = std::chrono::steady_clock::now();

    std::chrono::duration<double> elapsed = end - start;
    return make_result("slab", elapsed, std::move(latencies));
}

static Result bench_arena_random(size_t ops,
                                 const std::vector<size_t>& sizes,
                                 size_t max_live,
                                 uint32_t seed) {
    allocator::ArenaAllocator arena;
    std::vector<int64_t> latencies;
    latencies.reserve(ops + (ops / max_live) + 1);

    std::mt19937 rng(seed);
    std::uniform_int_distribution<size_t> size_dist(0, sizes.size() - 1);

    size_t live = 0;
    auto start = std::chrono::steady_clock::now();
    for (size_t i = 0; i < ops; ++i) {
        size_t size = sizes[size_dist(rng)];
        auto op_start = std::chrono::steady_clock::now();
        (void)arena.allocate(size);
        auto op_end = std::chrono::steady_clock::now();
        latencies.push_back(
            std::chrono::duration_cast<std::chrono::nanoseconds>(op_end - op_start)
                .count());
        ++live;
        if (live >= max_live) {
            auto reset_start = std::chrono::steady_clock::now();
            arena.reset();
            auto reset_end = std::chrono::steady_clock::now();
            latencies.push_back(
                std::chrono::duration_cast<std::chrono::nanoseconds>(reset_end - reset_start)
                    .count());
            live = 0;
        }
    }
    if (live > 0) {
        auto reset_start = std::chrono::steady_clock::now();
        arena.reset();
        auto reset_end = std::chrono::steady_clock::now();
        latencies.push_back(
            std::chrono::duration_cast<std::chrono::nanoseconds>(reset_end - reset_start)
                .count());
    }
    auto end = std::chrono::steady_clock::now();

    std::chrono::duration<double> elapsed = end - start;
    return make_result("arena", elapsed, std::move(latencies));
}

static void print_result(const Result& result) {
    double ops_per_sec = static_cast<double>(result.operations) / result.seconds;
    std::cout << result.label << ": " << ops_per_sec << " ops/sec";
    if (result.has_latency) {
        std::cout << " (p50=" << result.p50_us << "us"
                  << ", p95=" << result.p95_us << "us"
                  << ", p99=" << result.p99_us << "us)";
    }
    std::cout << std::endl;
}

static void print_usage(const char* name) {
    std::cout << "Usage: " << name
              << " [--ops N] [--sizes a,b,c] [--pattern seq|random]"
              << " [--max-live N] [--seed N]" << std::endl;
}

static std::vector<size_t> parse_sizes(const std::string& value) {
    std::vector<size_t> sizes;
    std::stringstream ss(value);
    std::string item;
    while (std::getline(ss, item, ',')) {
        if (item.empty()) {
            continue;
        }
        sizes.push_back(static_cast<size_t>(std::stoull(item)));
    }
    return sizes;
}

} // namespace

int main(int argc, char** argv) {
    size_t ops = 500000;
    std::vector<size_t> sizes = {8, 16, 24, 32, 48, 64, 96, 128, 256, 512, 1024};
    Pattern pattern = Pattern::Sequential;
    size_t max_live = 4096;
    uint32_t seed = 12345;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--ops" && i + 1 < argc) {
            ops = static_cast<size_t>(std::stoull(argv[++i]));
        } else if (arg == "--sizes" && i + 1 < argc) {
            sizes = parse_sizes(argv[++i]);
            if (sizes.empty()) {
                std::cerr << "--sizes requires at least one value" << std::endl;
                return 1;
            }
        } else if (arg == "--pattern" && i + 1 < argc) {
            std::string value = argv[++i];
            if (value == "seq") {
                pattern = Pattern::Sequential;
            } else if (value == "random") {
                pattern = Pattern::Random;
            } else {
                std::cerr << "--pattern must be seq or random" << std::endl;
                return 1;
            }
        } else if (arg == "--max-live" && i + 1 < argc) {
            max_live = static_cast<size_t>(std::stoull(argv[++i]));
            if (max_live == 0) {
                std::cerr << "--max-live must be > 0" << std::endl;
                return 1;
            }
        } else if (arg == "--seed" && i + 1 < argc) {
            seed = static_cast<uint32_t>(std::stoul(argv[++i]));
        } else if (arg == "--help") {
            print_usage(argv[0]);
            return 0;
        } else {
            print_usage(argv[0]);
            return 1;
        }
    }

    std::cout << "Allocator benchmark (" << ops << " ops)" << std::endl;

    Result r1;
    Result r2;
    Result r3;
    if (pattern == Pattern::Sequential) {
        r1 = bench_new_delete_seq(ops, sizes);
        r2 = bench_slab_seq(ops, sizes);
        r3 = bench_arena_seq(ops, sizes);
    } else {
        r1 = bench_new_delete_random(ops, sizes, max_live, seed);
        r2 = bench_slab_random(ops, sizes, max_live, seed);
        r3 = bench_arena_random(ops, sizes, max_live, seed);
    }

    print_result(r1);
    print_result(r2);
    print_result(r3);

    return 0;
}
