# Custom Memory Allocator (Slab + Arena)

This project provides a slab allocator for small, frequent allocations, an arena allocator for fast bump allocation, and optional debug tooling (leak tracking and guard pages). A simple benchmark compares against `new/delete`.

## Features
- Slab allocator with fixed size classes and free lists
- Arena allocator with bump-pointer blocks
- Stats: total allocated, total freed, peak usage
- Debug mode: leak tracking + guarded allocations (page-protected)
- Benchmark workloads for allocation throughput

## Build
```bash
cmake -S . -B build
cmake --build build
```

## Run
```bash
./build/allocator_bench
```

### Benchmark options
```bash
./build/allocator_bench --ops 1000000 --sizes 8,16,32,64,128,256
./build/allocator_bench --ops 500000 --pattern random --max-live 2048 --seed 42
```

## Tests
```bash
ctest --test-dir build
```

## Debug tooling
Debug tracking and guard pages are enabled by default. You can disable them:
```bash
cmake -S . -B build -DENABLE_ALLOCATOR_DEBUG=OFF
cmake --build build
```

## Notes
- Guard pages are only applied to large allocations to avoid heavy overhead.
- The slab allocator targets small allocations up to 4096 bytes.
