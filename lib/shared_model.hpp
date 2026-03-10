#ifndef SHARED_MODEL_HPP
#define SHARED_MODEL_HPP

#include <cstdint>
#include <map>
#include <string>

// Type alias for 8-bit identifiers used throughout the model
using Id8 = std::uint8_t;

/**
 * CalibrationParameter - Represents a single calibration value
 * Located in shared memory, identified by an 8-bit ID
 */
struct CalibrationParameter {
    Id8 id;
    double value;
    
    CalibrationParameter() : id(0), value(0.0) {}
    CalibrationParameter(Id8 id_, double value_) : id(id_), value(value_) {}
};

/**
 * CalibrationSegment - A unit of calibration containing multiple parameters
 * Maps parameter IDs to their values
 */
struct CalibrationSegment {
    Id8 id;
    // Using std::pmr types will be substituted via typedef in actual usage
    // This is a template that will be instantiated with pmr allocators
    
    CalibrationSegment() : id(0) {}
    explicit CalibrationSegment(Id8 id_) : id(id_) {}
};

/**
 * Measurement - A single measurement within an event
 * Identified by an 8-bit ID, contains a numeric value and timestamp
 */
struct Measurement {
    Id8 id;
    double value;
    std::uint64_t timestamp_us;  // Microseconds
    
    Measurement() : id(0), value(0.0), timestamp_us(0) {}
    Measurement(Id8 id_, double value_, std::uint64_t ts) 
        : id(id_), value(value_), timestamp_us(ts) {}
};

/**
 * Event - An event containing multiple measurements
 * Typically triggered by a sensor reading or periodic sampling
 */
struct Event {
    std::uint64_t timestamp_us;  // Event timestamp
    
    Event() : timestamp_us(0) {}
    explicit Event(std::uint64_t ts) : timestamp_us(ts) {}
};

/**
 * Application - Root data structure for the shared application model
 * 
 * Layout in shared memory:
 * - Application ID (8-bit)
 * - Calibration Segments map: segment_id -> CalibrationSegment
 * - Events map: event_timestamp -> Event
 *   - Each Event contains measurements: measurement_id -> Measurement
 * 
 * IMPORTANT: This structure uses PMR allocators which are templated.
 * The actual instantiation happens in the IPC applications.
 */
struct Application {
    Id8 app_id;
    
    Application() : app_id(0) {}
    explicit Application(Id8 id) : app_id(id) {}
};

/**
 * SharedMemoryLayout - Metadata for the shared memory region
 * 
 * This header is placed at a fixed offset in shared memory to allow
 * multiple processes to find and validate the data structure.
 */
struct SharedMemoryLayout {
    static constexpr std::uint32_t MAGIC = 0xDEADBEEF;
    static constexpr std::uint32_t VERSION = 1;
    
    std::uint32_t magic;           // Validation magic number
    std::uint32_t version;         // Layout version for compatibility
    Id8 app_id;                   // Application ID
    std::uint64_t created_time_us; // When the shared memory was created
    std::size_t used_bytes;        // Bytes used in shared memory
    std::size_t total_bytes;       // Total shared memory capacity
    bool poisoned;                 // OOM poison flag from allocator
    std::uint8_t padding[7];       // Align to 64 bytes for cache-line efficiency
    
    SharedMemoryLayout() 
        : magic(MAGIC), version(VERSION), app_id(0), 
          created_time_us(0), used_bytes(0), total_bytes(0), 
          poisoned(false) {}
    
    bool is_valid() const {
        return magic == MAGIC && version == VERSION;
    }
};

#endif // SHARED_MODEL_HPP
