#ifndef SHARED_APP_IPC_HPP
#define SHARED_APP_IPC_HPP

#include "shared_model.hpp"
#include "pmr_types.hpp"
#include <memory_resource>
#include <cstdint>

/**
 * Concrete instantiation of application model using PMR allocators
 * 
 * These types are used for in-process and inter-process communication
 * with data structures allocated in shared memory via SharedMonotonicResource.
 */

// Measurement collection within an event
using MeasurementMap = map<Id8, Measurement>;

// Event structure with measurements (keyed by timestamp)
using EventData = map<std::uint64_t, Event>;

// Calibration parameters within a segment
using ParameterMap = map<Id8, CalibrationParameter>;

struct CalibrationSegmentData {
    Id8 id;
    ParameterMap parameters;
    
    // Default constructor with default PMR allocator
    // This is needed for PMR map insertion semantics
    CalibrationSegmentData() noexcept 
        : id(0), parameters(std::pmr::get_default_resource()) {}
    
    explicit CalibrationSegmentData(Id8 id_, memory_resource* res) noexcept
        : id(id_), parameters(res) {}
};

// Calibration segments collection
using CalibrationSegmentMap = map<Id8, CalibrationSegmentData>;

/**
 * ApplicationData - Concrete shared application model
 * 
 * Instantiated in shared memory with the SharedMonotonicResource allocator.
 * Multiple processes can attach to the same shared memory region and access
 * this structure concurrently.
 * 
 * Thread-safety model:
 * - reads: Memory-safe (PMR containers are not internally synchronized)
 * - writes: NOT thread-safe across processes without external sync
 *   (The user would need to add std::mutex in shared memory if required)
 * 
 * IPC Limitation: Raw pointers in PMR containers are process-relative.
 * Currently: Works for shared processes in same address space.
 * For separate processes: Would need offset-based pointers or message passing.
 */
struct ApplicationData {
    SharedMemoryLayout header;
    Id8 app_id;
    volatile std::uint32_t ready_flag = 0;  // Producer sets to 1 when data ready, consumer reads
    std::uint8_t padding[3];  // Align to 8 bytes
    CalibrationSegmentMap calibration_segments;
    EventData events;
    
    // Default constructor with default PMR allocator
    ApplicationData() noexcept 
        : app_id(0), 
          ready_flag(0),
          calibration_segments(std::pmr::get_default_resource()), 
          events(std::pmr::get_default_resource()) {
        // Initialize header fields to valid defaults
        header.magic = SharedMemoryLayout::MAGIC;
        header.version = SharedMemoryLayout::VERSION;
        header.app_id = 0;
        header.created_time_us = 0;
        header.used_bytes = 0;
        header.total_bytes = 0;
        header.poisoned = false;
    }
    
    explicit ApplicationData(Id8 id, memory_resource* res) noexcept
        : app_id(id), 
          ready_flag(0),
          calibration_segments(res), 
          events(res) {
        // Initialize header fields with provided app_id
        header.magic = SharedMemoryLayout::MAGIC;
        header.version = SharedMemoryLayout::VERSION;
        header.app_id = id;
        header.created_time_us = 0;  // Will be set by producer after creation
        header.used_bytes = 0;
        header.total_bytes = 0;
        header.poisoned = false;
    }
};

#endif // SHARED_APP_IPC_HPP
