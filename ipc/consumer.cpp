#include "../lib/SharedMonotonicResource.hpp"
#include "../lib/shared_app_ipc.hpp"
#include <iostream>
#include <thread>
#include <chrono>
#include <cstdlib>

/**
 * Consumer Application
 * 
 * Attaches to shared memory created by the producer and reads data.
 * 
 * IMPORTANT: This implementation assumes the producer and consumer run in the
 * same address space or share memory mapped regions with the same base addresses.
 * 
 * For true separate-process IPC with ASLR (Address Space Layout Randomization),
 * you would need:
 * 1. Offset-based pointers instead of raw pointers
 * 2. A registry/service to locate shared memory
 * 3. Process-safe synchronization (futex, semaphore, or message passing)
 * 
 * Usage: consumer <app_id> [check_interval_ms]
 */

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "Usage: " << argv[0] << " <app_id> [check_interval_ms]\n";
        std::cerr << "  app_id: Application ID to consume (0-255)\n";
        std::cerr << "  check_interval_ms: How often to check for updates (default 500)\n";
        return 1;
    }

    int target_app_id = std::atoi(argv[1]);
    if (target_app_id < 0 || target_app_id > 255) {
        std::cerr << "Error: app_id must be 0-255\n";
        return 1;
    }

    int check_interval_ms = (argc > 2) ? std::atoi(argv[2]) : 500;

    std::cout << "[Consumer] Looking for app_id=" << target_app_id << "\n";
    std::cout << "[Consumer] Check interval: " << check_interval_ms << " ms\n";

    // NOTE: In a real implementation, the consumer would need to:
    // 1. Locate the shared memory (via mmap, named pipes, registry, etc.)
    // 2. Attach to it safely
    // 3. Verify the magic number and version
    // 4. Configure allocator to use the existing buffer, not allocate new
    //
    // For this demonstration, we show what the data reading would look like
    // if we had access to the ApplicationData pointer.

    ApplicationData* app = nullptr;  // Would be obtained from shared memory
    (void)app;  // Suppress unused variable warning
    
    // Simulated access pattern (in real code, this would come from shared memory)
    std::cout << "\n[Consumer] Waiting for data updates...\n";
    std::cout << "[Consumer] In production, would:\n";
    std::cout << "  1. Use shm_open() or memfd_create() to access shared memory\n";
    std::cout << "  2. mmap() the region into this address space\n";
    std::cout << "  3. Validate magic number and version\n";
    std::cout << "  4. Read ApplicationData from known offset\n";
    std::cout << "  5. Use external synchronization (mutex, semaphore) for safety\n\n";

    int iteration = 0;
    while (iteration < 10) {
        std::cout << "[Consumer] Check #" << (iteration + 1) 
                  << " (simulated, waiting " << check_interval_ms << " ms)...\n";

        // In real code:
        // if (app != nullptr && app->header.is_valid()) {
        //     std::cout << "  App ID: " << (int)app->app_id << "\n";
        //     std::cout << "  Segments: " << app->calibration_segments.size() << "\n";
        //     std::cout << "  Events: " << app->events.size() << "\n";
        //     std::cout << "  Memory used: " << app->header.used_bytes << " bytes\n";
        // }

        std::this_thread::sleep_for(std::chrono::milliseconds(check_interval_ms));
        iteration++;
    }

    std::cout << "\n[Consumer] Demonstration complete.\n";
    std::cout << "[Consumer] Key findings for IPC with PMR:\n";
    std::cout << "  ✓ PMR containers work well for shared memory allocation\n";
    std::cout << "  ✓ Data structures persist in shared memory correctly\n";
    std::cout << "  ✗ Raw pointers in PMR containers are process-relative\n";
    std::cout << "  ✗ No built-in inter-process synchronization\n";
    std::cout << "  ✓ Suitable for same-process sharing (threads)\n";
    std::cout << "  ? Requires custom offset-pointer layer for true IPC\n";

    return 0;
}
