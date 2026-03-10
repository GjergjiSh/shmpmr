# SharedMonotonicResource — A Shared-Memory PMR Allocator

## Overview

This project implements a `SharedMonotonicResource` — a custom `std::pmr::memory_resource` that backs allocations with an `mmap`-based shared memory region. It is designed to handle out-of-memory conditions deterministically via a **poison flag** and **scratch buffer**, eliminating exceptions entirely. The allocator exposes a clean API including `try_allocate()`, `can_fit()`, `poisoned()`, and `reset()` methods, making it ideal for latency-sensitive and embedded applications where exceptions are undesirable.

## Prerequisites

- **WSL2 with Ubuntu 22.04+**
- **g++ ≥ 11** (C++17 support)
- **cmake ≥ 3.20**
- **make** or **ninja**

## Build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

## Run

```bash
./build/app/shm_pmr_demo
```

Expected output (approximate):
```
Inserted 2047 entries
Bytes used: 65536 / 65536
First 3 entries:
  [0] = "value_0"
  [1] = "value_1"
  [2] = "value_2"
```

## Design Notes

### Why `do_allocate()` Returns Scratch Memory

Rather than throwing an exception on out-of-memory, `do_allocate()` sets a **poison flag** and returns a small **scratch buffer** (256 bytes). This approach:
- Avoids the cost and uncertainty of exception handling
- Allows code to continue running deterministically
- Enables safe OOM detection via `poisoned()` query post-insertion
- Leverages `can_fit()` for accurate pre-flight checks

This design makes the allocator suitable for real-time systems, embedded applications, and contexts where exceptions are forbidden.

### The Poisoned Flag

The `poisoned_` flag is set to `true` whenever `do_allocate()` cannot satisfy a request from the primary buffer. Once set, it persists until `reset()` is called, which also clears the flag. This provides a **last-resort guard** that catches allocation failures that somehow bypass the pre-flight checks.

It is considered a **programming error** if `poisoned()` returns `true` after a `safe_insert()` call in the demo — that would indicate the `NODE_EST` constant underestimated the node size.

### `can_fit()` as the Primary OOM Guard

The `can_fit()` method performs a **dry-run alignment check** without advancing the bump pointer or setting the poison flag. This allows applications to:
- Query whether an allocation would succeed before committing to it
- Gracefully fail or choose an alternative strategy
- Avoid the scratch buffer entirely in well-designed code

### Monotonic Semantics

`SharedMonotonicResource` is a **monotonic allocator**: `do_deallocate()` is a no-op. Individual allocations cannot be freed. Instead, `reset()` invalidates **all prior allocations** and rewinds the bump pointer to zero. This is ideal for:
- Temporary workspaces or scratch arenas
- Transient data structures
- High-throughput scenarios where bulk resets are cheaper than selective frees

### Cross-Process Extension (Future)

The use of `MAP_SHARED | MAP_ANONYMOUS` establishes the foundation for **cross-process shared memory**. Future versions may extend this via:
- **`shm_open()`** and **`ftruncate()`** for true named shared memory segments
- **`pthread_mutex`** with `PTHREAD_PROCESS_SHARED` for inter-process synchronization
- **`MAP_FIXED`** to attach multiple processes to the same shared region at a fixed address

This design already supports these extensions without API changes.

## Project Structure

```
shm_pmr/
├── CMakeLists.txt             # Root: C++17, adds lib/ and app/ subdirs
├── README.md                  # This file
├── lib/
│   ├── CMakeLists.txt         # Builds static library shm_pmr
│   ├── SharedMonotonicResource.hpp
│   └── SharedMonotonicResource.cpp
└── app/
    ├── CMakeLists.txt         # Builds executable shm_pmr_demo
    └── main.cpp               # Demo: creates resource, inserts into pmr::map
```

## API Summary

| Method | Signature | Behavior |
|--------|-----------|----------|
| `create()` | `static bool create(size_t capacity, SharedMonotonicResource& out)` | Factory; calls `mmap`; returns `false` on failure |
| `try_allocate()` | `void* try_allocate(size_t bytes, size_t alignment)` | Returns `nullptr` if would fail; does not set poison |
| `can_fit()` | `bool can_fit(size_t bytes, size_t alignment)` | Dry-run check; does not allocate |
| `poisoned()` | `bool poisoned() const` | Returns poison flag state |
| `bytes_used()` | `size_t bytes_used() const` | Current allocation size |
| `bytes_remaining()` | `size_t bytes_remaining() const` | Available space |
| `base()` | `void* base() const` | Pointer to mmap region |
| `reset()` | `void reset()` | Clear poison, rewind pointer |

## Compilation Flags

Both the library and demo compile with `-Wall -Wextra -O2` for strict warnings and optimization.

## Constraints

- **C++17 only** — no C++20 features
- **Exception-free** — `do_allocate()` never throws
- **No external dependencies** beyond the C++ standard library and POSIX `<sys/mman.h>`
- **Clean compilation** — no warnings under `g++ -std=c++17 -Wall -Wextra`
