# Shared Memory IPC Example

This directory demonstrates inter-process communication (IPC) using the `SharedMonotonicResource` allocator with PMR (Polymorphic Resource) containers.

## Overview

The example implements a realistic application model with:

- **Application**: Top-level container with an 8-bit ID
- **Calibration Segments**: Map of calibration data, each containing parameters
- **Events**: Timestamped events with measurements
- **Measurements**: Individual sensor readings with 8-bit IDs

All data structures are allocated in shared memory using `SharedMonotonicResource` and stored in `std::pmr::map` containers.

## Architecture

```
┌─────────────────────────────────────┐
│      Shared Memory Region           │
├─────────────────────────────────────┤
│  SharedMemoryLayout (metadata)      │
│  ├─ Magic number (validation)       │
│  ├─ Version (compatibility)         │
│  ├─ Timestamps & usage stats        │
│  └─ Poison flag (OOM detection)     │
├─────────────────────────────────────┤
│  ApplicationData (allocated via new)│
│  ├─ App ID                          │
│  ├─ CalibrationSegmentMap           │
│  │  ├─ Segment 0                    │
│  │  │  └─ ParameterMap              │
│  │  ├─ Segment 1                    │
│  │  │  └─ ParameterMap              │
│  │  └─ ...                          │
│  └─ EventData (timestamp → Event)   │
│     ├─ Event 1 (timestamp)          │
│     ├─ Event 2 (timestamp)          │
│     └─ ...                          │
└─────────────────────────────────────┘
```

## Building

```bash
# Build only IPC applications
./scripts/build_ipc.sh

# Or build everything
./scripts/build_all.sh
```

## Running

### Producer (creates shared memory and populates data)

```bash
./build/ipc/producer <app_id> [capacity_kb]

# Example: Create 512 KB shared memory region for app ID 1
./build/ipc/producer 1 512
```

Output:
```
[Producer] Starting with app_id=1, capacity=512 KB
[Producer] Shared memory created at 0x7f4ce2c8d000
[Producer] ApplicationData allocated, populating data...
[Producer] Added 3 calibration segments
[Producer] Added 5 events

=== Shared Memory Summary ===
App ID: 1
Calibration Segments: 3
  Segment 0: 4 parameters
  Segment 1: 4 parameters
  Segment 2: 4 parameters
Total Parameters: 12
Events: 5
Memory used: 1392 / 524288 bytes
OOM poison flag: clear

[Producer] Data populated successfully.
[Producer] Keeping shared memory alive...
```

### Consumer (attaches to shared memory and reads data)

```bash
./build/ipc/consumer <app_id> [check_interval_ms]

# Example: Check for app ID 1 every 500 ms
./build/ipc/consumer 1 500
```

## Key Findings: PMR for IPC

### ✓ What Works Well

1. **Memory Allocation**: PMR containers integrate seamlessly with shared memory
   - Allocations in `SharedMonotonicResource` persist across objects
   - No fragmenting allocators needed
   - Deterministic allocation patterns

2. **Data Persistence**: Objects in shared memory remain valid
   - Map structures persist correctly
   - String data retains values
   - Numeric fields unchanged

3. **Single-Address-Space Sharing**: Works well for threads/child processes
   - Both producer and consumer can access same data structures
   - Suitable for same-process parallel workloads
   - No address translation needed

### ✗ Current Limitations

1. **Raw Pointers Are Process-Relative**
   - PMR maps store raw pointers to strings, nodes, etc.
   - These pointers are only valid in the process that created them
   - With ASLR (Address Space Layout Randomization), separate processes get different base addresses
   - Solution needed: Offset-based pointers instead of raw pointers

2. **No Built-in Inter-Process Synchronization**
   - PMR containers are not thread-safe across processes
   - Need external synchronization: mutexes, semaphores, or message passing
   - Standard library mutexes cannot cross process boundaries

3. **IPC Infrastructure Not Included**
   - Shared memory creation/attachment requires:
     - `shm_open()` or `memfd_create()` for POSIX systems
     - `CreateFileMapping()` for Windows
     - Service discovery mechanism
     - Memory mapping and validation logic

### ? Future Enhancements

To support true inter-process IPC with separate processes:

1. **Implement Offset-Based Pointers**
   ```cpp
   template<typename T>
   class OffsetPtr {
       uintptr_t offset_from_base;
       // Arithmetic to convert offset to actual pointer based on allocator base
   };
   ```

2. **Add Process-Safe Synchronization**
   ```cpp
   struct SharedAppData {
       std::mutex data_lock;  // Requires PTHREAD_PROCESS_SHARED
       ApplicationData data;
   };
   ```

3. **Implement Memory Mapping Helpers**
   ```cpp
   class SharedMemoryRegion {
       int fd;
       void* base;
       std::size_t size;
       // Handles mmap/munmap, validation, cleanup
   };
   ```

## Files

- `shared_model.hpp` - Domain model definitions (Id8, Measurement, Event, etc.)
- `shared_app_ipc.hpp` - PMR container type definitions
- `producer.cpp` - Creates shared memory and populates it with test data
- `consumer.cpp` - Demonstrates how to attach to and read from shared memory

## Performance Characteristics

- **Memory Used** (test run): 1.3 KB / 512 KB
  - 3 calibration segments with 12 parameters total
  - 5 events
  - Very efficient packing with monotonic allocator

- **Allocation Time**: O(1) per object
- **Data Access**: Direct pointer dereference (as fast as non-shared memory)

## Limitations in Current Automotive Context

⚠️ **Not suitable for true IPC without additional work:**

For automotive real-time systems requiring separate processes:
1. Need offset-based pointers for ASLR compatibility
2. Need process-safe synchronization for deterministic behavior
3. Consider message-passing protocols for safety-critical systems
4. Evaluate CAN/LIN message definitions for inter-ECU communication

✓ **Suitable for:**
- Multi-threaded applications in single process
- Data sharing between threads with controlled lifetime
- Test harnesses and development environments
- Single-process applications with dynamic allocation requirements

## See Also

- [SharedMonotonicResource Documentation](../lib/SharedMonotonicResource.hpp)
- [PMR Types](../lib/pmr_types.hpp)
- [Test Suite](../test/test_shared_monotonic_resource.cpp)
