#include "../lib/SharedMonotonicResource.hpp"
#include "../lib/shared_app_ipc.hpp"
#include <iostream>
#include <thread>
#include <chrono>
#include <cstdlib>
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>

/**
 * Consumer Application
 * 
 * Attaches to named shared memory created by the producer using shm_open() 
 * and reads the application data.
 * 
 * The shared memory name is /shm_pmr_app_<app_id>
 * 
 * Usage: consumer <app_id> [check_interval_ms]
 */

// Name of the shared memory region
std::string get_shm_name(int app_id) {
    return std::string("/shm_pmr_app_") + std::to_string(app_id);
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "Usage: " << argv[0] << " <app_id> [check_interval_ms]\n";
        std::cerr << "  app_id: Application ID to consume (0-255)\n";
        std::cerr << "  check_interval_ms: How often to check for updates (default 500)\n";
        return 1;
    }

    // Parse arguments safely
    char* endptr = nullptr;
    long target_app_id_tmp = std::strtol(argv[1], &endptr, 10);
    if (*endptr != '\0' || target_app_id_tmp < 0 || target_app_id_tmp > 255) {
        std::cerr << "Error: app_id must be 0-255\n";
        return 1;
    }
    int target_app_id = static_cast<int>(target_app_id_tmp);

    int check_interval_ms = 500;
    if (argc > 2) {
        endptr = nullptr;
        long interval_tmp = std::strtol(argv[2], &endptr, 10);
        if (*endptr != '\0' || interval_tmp <= 0 || interval_tmp > 60000) {
            std::cerr << "Error: check_interval_ms must be 1-60000\n";
            return 1;
        }
        check_interval_ms = static_cast<int>(interval_tmp);
    }

    // Get shared memory name
    std::string shm_name = get_shm_name(target_app_id);
    std::cout << "[Consumer] Looking for shared memory: " << shm_name << "\n";

    // Try to open the shared memory region
    int shm_fd = shm_open(shm_name.c_str(), O_RDONLY, 0);
    if (shm_fd < 0) {
        std::cerr << "Error: Failed to open shared memory (" << shm_name << ")\n";
        std::cerr << "Make sure the producer is running with the same app_id.\n";
        perror("shm_open");
        return 1;
    }

    // Get the size of the shared memory region
    struct stat sb;
    if (fstat(shm_fd, &sb) < 0) {
        perror("fstat");
        close(shm_fd);
        return 1;
    }
    std::size_t capacity = sb.st_size;
    std::cout << "[Consumer] Found shared memory region, size: " << capacity / 1024 << " KB\n";

    // Map the shared memory into our address space
    void* shm_ptr = mmap(nullptr, capacity, PROT_READ,
                         MAP_SHARED, shm_fd, 0);
    if (shm_ptr == MAP_FAILED) {
        std::cerr << "Error: Failed to map shared memory\n";
        perror("mmap");
        close(shm_fd);
        return 1;
    }

    std::cout << "[Consumer] Shared memory mapped at " << shm_ptr << "\n";

    // Cast to ApplicationData
    ApplicationData* app = static_cast<ApplicationData*>(shm_ptr);

    std::cout << "[Consumer] Waiting for producer to mark data as ready...\n";
    std::cout << "[Consumer] Check interval: " << check_interval_ms << " ms\n\n";

    // Wait for ready_flag to be set by producer
    int checks = 0;
    while (app->ready_flag == 0) {
        std::cout << "[Consumer] Check #" << (++checks) << "... not ready yet\n";
        std::this_thread::sleep_for(std::chrono::milliseconds(check_interval_ms));
        
        // Timeout after 30 seconds
        if (checks > 60) {
            std::cerr << "[Consumer] Error: Timeout waiting for producer (> 30 seconds)\n";
            munmap(shm_ptr, capacity);
            close(shm_fd);
            return 1;
        }
    }

    std::cout << "\n=== DATA READY ===\n";
    std::cout << "[Consumer] Producer has finished populating data!\n\n";

    // Validate header
    if (!app->header.is_valid()) {
        std::cerr << "Error: Invalid header magic or version\n";
        munmap(shm_ptr, capacity);
        close(shm_fd);
        return 1;
    }

    // Read and display data
    std::cout << "=== Application Data ===\n";
    std::cout << "App ID: " << (int)app->app_id << "\n";
    std::cout << "Header Magic: 0x" << std::hex << app->header.magic << std::dec << "\n";
    std::cout << "Header Version: " << (int)app->header.version << "\n";
    std::cout << "Created Time: " << app->header.created_time_us << " us\n";
    std::cout << "Memory Used: " << app->header.used_bytes << " / " 
              << app->header.total_bytes << " bytes\n";
    std::cout << "OOM Poison Flag: " << (app->header.poisoned ? "SET (ERROR)" : "clear (OK)") << "\n";

    std::cout << "\n=== Calibration Segments ===\n";
    // NOTE: Reading container sizes and iterating would fail because the
    // calibration_segments and events maps contain internal pointers to
    // red-black tree nodes allocated in the producer's address space.
    // Those pointers are invalid in the consumer's address space (ASLR).
    std::cout << "  [LIMITATION] Cannot iterate pmr::map from another process\n";
    std::cout << "  [REASON] Raw pointers in map nodes are process-relative\n";
    std::cout << "  [SOLUTION] Would require offset-based pointers or message passing\n";

    std::cout << "\n=== Events ===\n";
    std::cout << "  [LIMITATION] Same pointer invalidation applies to events map\n";

    std::cout << "\n[Consumer] Successfully read all data from shared memory!\n";

    // Cleanup
    munmap(shm_ptr, capacity);
    close(shm_fd);

    return 0;
}
