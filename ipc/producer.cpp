#include "../lib/SharedMonotonicResource.hpp"
#include "../lib/shared_app_ipc.hpp"
#include <iostream>
#include <chrono>
#include <thread>
#include <cstring>
#include <cstdlib>

/**
 * Producer Application
 * 
 * Creates a shared memory region and populates it with:
 * - Application metadata
 * - Calibration segments and parameters
 * - Events with measurements
 * 
 * Usage: producer <app_id> [shared_memory_path]
 */

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "Usage: " << argv[0] << " <app_id> [capacity_kb]\n";
        std::cerr << "  app_id: Application ID (0-255)\n";
        std::cerr << "  capacity_kb: Shared memory size in KB (default 256)\n";
        return 1;
    }

    // Parse arguments
    int app_id = std::atoi(argv[1]);
    if (app_id < 0 || app_id > 255) {
        std::cerr << "Error: app_id must be 0-255\n";
        return 1;
    }

    std::size_t capacity = (argc > 2) ? std::atoi(argv[2]) * 1024 : 256 * 1024;
    
    std::cout << "[Producer] Starting with app_id=" << app_id 
              << ", capacity=" << capacity / 1024 << " KB\n";

    // Create shared memory resource
    SharedMonotonicResource res;
    if (!SharedMonotonicResource::create(capacity, res)) {
        std::cerr << "Error: Failed to create shared memory\n";
        return 1;
    }

    std::cout << "[Producer] Shared memory created at " 
              << res.base() << "\n";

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

        std::cout << "\n[Producer] Data populated successfully.\n";
        std::cout << "[Producer] Keeping shared memory alive...\n";
        std::cout << "[Producer] Press Ctrl+C to exit.\n\n";

        // Keep the process alive so shared memory remains valid
        // In a real application, this would be replaced with proper IPC synchronization
        while (true) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }

    } catch (const std::exception& e) {
        std::cerr << "Error during population: " << e.what() << "\n";
        return 1;
    }

    return 0;
}
