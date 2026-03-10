#include "../lib/SharedMonotonicResource.hpp"
#include "../lib/shared_app_ipc.hpp"
#include <iostream>
#include <chrono>
#include <thread>
#include <cstring>
#include <cstdlib>
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>

/**
 * Producer Application
 * 
 * Creates a named shared memory region using shm_open() and populates it with:
 * - Application metadata
 * - Calibration segments and parameters
 * - Events with measurements
 * 
 * The shared memory name is /shm_pmr_app_<app_id>
 * 
 * Usage: producer <app_id> [capacity_kb]
 */

// Name of the shared memory region
std::string get_shm_name(int app_id) {
    return std::string("/shm_pmr_app_") + std::to_string(app_id);
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "Usage: " << argv[0] << " <app_id> [capacity_kb]\n";
        std::cerr << "  app_id: Application ID (0-255)\n";
        std::cerr << "  capacity_kb: Shared memory size in KB (default 256)\n";
        return 1;
    }

    // Parse arguments safely
    char* endptr = nullptr;
    long app_id_tmp = std::strtol(argv[1], &endptr, 10);
    if (*endptr != '\0' || app_id_tmp < 0 || app_id_tmp > 255) {
        std::cerr << "Error: app_id must be 0-255\n";
        return 1;
    }
    int app_id = static_cast<int>(app_id_tmp);

    std::size_t capacity = 256 * 1024;  // Default: 256 KB
    if (argc > 2) {
        endptr = nullptr;
        long capacity_kb_tmp = std::strtol(argv[2], &endptr, 10);
        if (*endptr != '\0' || capacity_kb_tmp <= 0 || capacity_kb_tmp > 1000000) {
            std::cerr << "Error: capacity_kb must be 1-1000000\n";
            return 1;
        }
        capacity = static_cast<std::size_t>(capacity_kb_tmp) * 1024;
    }
    
    std::cout << "[Producer] Starting with app_id=" << app_id 
              << ", capacity=" << capacity / 1024 << " KB\n";

    // Get shared memory name
    std::string shm_name = get_shm_name(app_id);
    std::cout << "[Producer] Using shared memory name: " << shm_name << "\n";

    // Clean up any existing shared memory region (from previous run)
    shm_unlink(shm_name.c_str());  // Ignore error if doesn't exist
    
    // Create named shared memory region
    int shm_fd = shm_open(shm_name.c_str(), O_CREAT | O_RDWR, 0666);
    if (shm_fd < 0) {
        std::cerr << "Error: Failed to create shared memory (" << shm_name << ")\n";
        perror("shm_open");
        return 1;
    }

    // Expand the shared memory to the desired capacity
    if (ftruncate(shm_fd, static_cast<off_t>(capacity)) < 0) {
        std::cerr << "Error: Failed to resize shared memory\n";
        perror("ftruncate");
        shm_unlink(shm_name.c_str());
        close(shm_fd);
        return 1;
    }

    // Map the shared memory into our address space
    void* shm_ptr = mmap(nullptr, capacity, PROT_READ | PROT_WRITE,
                         MAP_SHARED, shm_fd, 0);
    if (shm_ptr == MAP_FAILED) {
        std::cerr << "Error: Failed to map shared memory\n";
        perror("mmap");
        shm_unlink(shm_name.c_str());
        close(shm_fd);
        return 1;
    }

    std::cout << "[Producer] Shared memory created and mapped at " 
              << shm_ptr << "\n";

    // Wrap the shared memory in SharedMonotonicResource
    SharedMonotonicResource res;
    if (!res.attach(shm_ptr, capacity)) {
        std::cerr << "Error: Failed to initialize resource with shared memory\n";
        munmap(shm_ptr, capacity);
        shm_unlink(shm_name.c_str());
        close(shm_fd);
        return 1;
    }

    std::cout << "[Producer] Allocating ApplicationData structure...\n";

    // Allocate application data structure
    ApplicationData* app = new (res.try_allocate(sizeof(ApplicationData), alignof(ApplicationData))) 
        ApplicationData(static_cast<Id8>(app_id), &res);

    if (app == nullptr) {
        std::cerr << "Error: Failed to allocate ApplicationData\n";
        return 1;
    }

    // Set metadata
    app->header.created_time_us = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    app->header.total_bytes = capacity;

    std::cout << "[Producer] ApplicationData allocated, populating data...\n";

    try {
        // Add calibration segments and parameters
        for (int seg_id = 0; seg_id < 3; ++seg_id) {
            CalibrationSegmentData seg(static_cast<Id8>(seg_id), &res);
            
            // Add calibration parameters to this segment
            for (int param_id = 0; param_id < 4; ++param_id) {
                double value = 10.0 + seg_id * 100.0 + param_id;
                seg.parameters.emplace(static_cast<Id8>(param_id), 
                                       CalibrationParameter(static_cast<Id8>(param_id), value));
            }
            
            app->calibration_segments.emplace(static_cast<Id8>(seg_id), seg);
        }

        std::cout << "[Producer] Added " << app->calibration_segments.size() 
                  << " calibration segments\n";

        // Add events with measurements
        auto now_us = std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();

        for (int event_idx = 0; event_idx < 5; ++event_idx) {
            std::uint64_t event_ts = now_us + (event_idx * 1000000);  // 1 second apart
            Event evt(event_ts);
            
            app->events.emplace(event_ts, evt);
        }

        std::cout << "[Producer] Added " << app->events.size() << " events\n";

        // Update usage stats
        app->header.used_bytes = res.bytes_used();
        app->header.poisoned = res.poisoned();

        // Signal to consumer that data is ready
        app->ready_flag = 1;

        // Print summary
        std::cout << "\n=== Shared Memory Summary ===\n";
        std::cout << "App ID: " << (int)app->app_id << "\n";
        std::cout << "Calibration Segments: " << app->calibration_segments.size() << "\n";
        
        int total_params = 0;
        for (const auto& [seg_id, seg] : app->calibration_segments) {
            std::cout << "  Segment " << (int)seg_id << ": " 
                      << seg.parameters.size() << " parameters\n";
            total_params += seg.parameters.size();
        }
        std::cout << "Total Parameters: " << total_params << "\n";
        
        std::cout << "Events: " << app->events.size() << "\n";
        std::cout << "Memory used: " << app->header.used_bytes << " / " 
                  << app->header.total_bytes << " bytes\n";
        std::cout << "OOM poison flag: " << (app->header.poisoned ? "SET" : "clear") << "\n";

        std::cout << "\n[Producer] Data populated successfully and marked ready.\n";
        std::cout << "[Producer] Keeping shared memory alive for consumer...\n";
        std::cout << "[Producer] Shared memory name: " << shm_name << "\n";
        std::cout << "[Producer] Run consumer separately to read the data.\n";
        std::cout << "[Producer] Press Ctrl+C to exit and clean up.\n\n";

        // Keep the process alive so shared memory remains valid
        // Consumer should attach and read while we're alive
        while (true) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }

    } catch (const std::exception& e) {
        std::cerr << "Error during population: " << e.what() << "\n";
        munmap(shm_ptr, capacity);
        shm_unlink(shm_name.c_str());
        close(shm_fd);
        return 1;
    }

    // Cleanup (rarely reached unless consumer exits first)
    munmap(shm_ptr, capacity);
    shm_unlink(shm_name.c_str());
    close(shm_fd);
    return 0;
}
