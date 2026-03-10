# SharedMonotonicResource — A Shared-Memory PMR Allocator

## Executive Summary (POC Status)

**This is a proof-of-concept**, not production-ready code. It demonstrates:
- ✅ A custom PMR allocator backed by mmap-shared memory
- ✅ Deterministic OOM handling via poison flag (no exceptions)
- ✅ Safe allocation via `try_allocate()` and `can_fit()` pre-flight checks
- ✅ Inter-process data sharing via named shared memory (shm_open)

**Known limitations** (acceptable for POC, must fix before scale):
- ❌ Not thread-safe; callers must synchronize across processes
- ❌ Scratch buffer reuse prevented (design limitation documented below)
- ❌ Objects with destructors not supported (POD-only)
- ⚠️  Raw pointers in PMR containers are address-space specific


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

---

## Limitations & Known Debt

### Thread Safety
- ❌ **Not thread-safe** across processes or threads without external synchronization
- The `can_fit() + try_allocate()` sequence is not atomic
- Multi-threaded access requires the caller to add mutex/semaphore protection
- For true inter-process safety, add `pthread_mutex` with `PTHREAD_PROCESS_SHARED` attribute

### Scratch Buffer Design
- One-time emergency fallback: the 256-byte scratch buffer is returned **once** on OOM
- Subsequent OOMs after scratch is used return `nullptr` (no re-entry)
- This is by design to prevent silent data loss from buffer reuse
- Callers **must check `poisoned()`immediately after operations** to catch OOM
- If poison flag is missed, allocations appear to succeed but may be invalid

### Objects with Destructors
- Only POD (plain old data) types are safe to use
- Calling `reset()` invalidates all prior allocations without running destructors
- Using non-POD types (e.g., std::vector, std::string as values) will leak resources
- Design choice: Monotonic allocators are not suitable for complex object graphs

### Address Space & ASLR
- Raw pointers in PMR containers are relative to the process address space
- For true separate-process IPC with ASLR (Address Space Layout Randomization):
  - Would need offset-based pointers instead of raw pointers
  - Would require a pointer-indirection layer for all pmr::map lookups
  - Raw PMR container iteration would break across processes
- Current implementation works for:
  - Shared parent/child processes (post-fork)
  - Same-address-space sharing (manual address pinning, not recommended)

### Cross-Process Extension (Future Work)
The use of `shm_open()` and `MAP_SHARED` establishes the foundation for cross-process sharing. Real implementation would require:
- Offset-based pointers (instead of raw ptrs) in all containers
- Process-safe synchronization (futex, named semaphore, or message passing)
- Version/epoch counters for safe multi-version concurrency
- Detailed review and testing under ASLR

---

## Cross-Extension (Future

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
├── POC_READINESS.md           # Comprehensive POC status report (READ THIS FIRST)
├── lib/
│   ├── CMakeLists.txt         # Builds static library shm_pmr
│   ├── SharedMonotonicResource.hpp
│   ├── SharedMonotonicResource.cpp
│   ├── pmr_types.hpp          # PMR type aliases
│   ├── shared_model.hpp       # Application data model
│   └── shared_app_ipc.hpp     # IPC types and synchronization
├── app/
│   ├── CMakeLists.txt         # Builds executable shm_pmr_demo
│   └── main.cpp               # Demo: creates PMR map, inserts entries
├── ipc/
│   ├── CMakeLists.txt
│   ├── producer.cpp           # Creates named shared memory, populates data
│   ├── consumer.cpp           # Attaches to shared memory, reads data
│   └── README.md              # IPC-specific documentation
├── test/
│   ├── CMakeLists.txt
│   └── test_shared_monotonic_resource.cpp  # 17 unit tests
└── scripts/
    ├── build_lib.sh
    ├── build_app.sh
    ├── build_tests.sh
    ├── build_ipc.sh
    ├── build_all.sh
    └── clean.sh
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
