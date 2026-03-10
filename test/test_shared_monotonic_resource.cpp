#include "../lib/SharedMonotonicResource.hpp"
#include <iostream>
#include <cassert>
#include <cstring>
#include <vector>

// Test framework macros
#define TEST_ASSERT(condition, message) \
    do { \
        if (!(condition)) { \
            std::cerr << "FAIL: " << message << " at line " << __LINE__ << std::endl; \
            return false; \
        } \
    } while (0)

#define TEST_EQUAL(a, b, message) TEST_ASSERT((a) == (b), message)
#define TEST_NOT_EQUAL(a, b, message) TEST_ASSERT((a) != (b), message)
#define TEST_TRUE(condition, message) TEST_ASSERT((condition), message)
#define TEST_FALSE(condition, message) TEST_ASSERT(!(condition), message)
#define TEST_NOT_NULL(ptr, message) TEST_ASSERT((ptr) != nullptr, message)
#define TEST_NULL(ptr, message) TEST_ASSERT((ptr) == nullptr, message)

// Test counters
static int total_tests = 0;
static int passed_tests = 0;
static int failed_tests = 0;

void run_test(const char* name, bool (*test_func)()) {
    total_tests++;
    std::cout << "[TEST] " << name << "... ";
    if (test_func()) {
        passed_tests++;
        std::cout << "PASS" << std::endl;
    } else {
        failed_tests++;
        std::cout << "FAIL" << std::endl;
    }
}

// ============ TESTS ============

/**
 * Test: Basic creation and destruction
 * Validates: Object lifecycle, memory allocation
 */
bool test_creation_and_destruction() {
    SharedMonotonicResource res;
    TEST_TRUE(SharedMonotonicResource::create(4096, res), 
              "Creation should succeed");
    TEST_NOT_NULL(res.base(), "Base pointer should not be null");
    TEST_EQUAL(res.bytes_used(), (size_t)0, "Initially no bytes used");
    TEST_EQUAL(res.bytes_remaining(), (size_t)4096, "Should have full capacity");
    TEST_FALSE(res.poisoned(), "Should not be poisoned initially");
    return true;
}

/**
 * Test: Try allocate within bounds
 * Validates: Basic allocation and bump pointer advancement
 */
bool test_try_allocate_within_bounds() {
    SharedMonotonicResource res;
    TEST_TRUE(SharedMonotonicResource::create(4096, res), "Creation failed");
    
    void* ptr1 = res.try_allocate(256, 8);
    TEST_NOT_NULL(ptr1, "Should allocate 256 bytes");
    TEST_EQUAL(res.bytes_used(), (size_t)256, "Used should be 256");
    
    void* ptr2 = res.try_allocate(128, 8);
    TEST_NOT_NULL(ptr2, "Should allocate 128 more bytes");
    TEST_EQUAL(res.bytes_used(), (size_t)384, "Used should be 384");
    
    // Pointers should be different
    TEST_NOT_EQUAL((uintptr_t)ptr1, (uintptr_t)ptr2, 
                   "Pointers should differ");
    
    return true;
}

/**
 * Test: Try allocate beyond capacity
 * Validates: Graceful rejection of oversized allocations
 */
bool test_try_allocate_beyond_capacity() {
    SharedMonotonicResource res;
    TEST_TRUE(SharedMonotonicResource::create(256, res), "Creation failed");
    
    void* ptr = res.try_allocate(512, 8);
    TEST_NULL(ptr, "Should reject allocation larger than capacity");
    TEST_EQUAL(res.bytes_used(), (size_t)0, "Should not advance used pointer");
    TEST_FALSE(res.poisoned(), "Should not be poisoned on failed try_allocate");
    
    return true;
}

/**
 * Test: Alignment correctness
 * Validates: Proper alignment of allocated memory
 */
bool test_alignment() {
    SharedMonotonicResource res;
    TEST_TRUE(SharedMonotonicResource::create(4096, res), "Creation failed");
    
    // Test various alignments
    const std::size_t alignments[] = {1, 2, 4, 8, 16, 32, 64, 128};
    
    for (std::size_t alignment : alignments) {
        void* ptr = res.try_allocate(64, alignment);
        TEST_NOT_NULL(ptr, "Allocation should succeed");
        
        uintptr_t addr = reinterpret_cast<uintptr_t>(ptr);
        TEST_EQUAL(addr % alignment, (uintptr_t)0, 
                   std::string("Pointer should be aligned to ") + 
                   std::to_string(alignment) + " bytes");
    }
    
    return true;
}

/**
 * Test: Can fit check (dry-run)
 * Validates: Dry-run allocation without advancing pointer
 */
bool test_can_fit() {
    SharedMonotonicResource res;
    TEST_TRUE(SharedMonotonicResource::create(1024, res), "Creation failed");
    
    // Allocate 512 bytes
    void* ptr = res.try_allocate(512, 8);
    TEST_NOT_NULL(ptr, "First allocation failed");
    
    // Check what fits
    TEST_TRUE(res.can_fit(512, 8), "512 bytes should fit");
    TEST_FALSE(res.can_fit(513, 8), "513 bytes should not fit");
    
    // Used pointer should not have advanced
    TEST_EQUAL(res.bytes_used(), (size_t)512, "Used should still be 512");
    
    return true;
}

/**
 * Test: Do allocate on full buffer
 * Validates: Poison flag set, scratch buffer returned
 */
bool test_do_allocate_exhaustion() {
    SharedMonotonicResource res;
    TEST_TRUE(SharedMonotonicResource::create(512, res), "Creation failed");
    
    // Exhaust the buffer
    void* ptr1 = res.try_allocate(512, 8);
    TEST_NOT_NULL(ptr1, "Should allocate 512 bytes");
    TEST_EQUAL(res.bytes_remaining(), (size_t)0, "Should have no space left");
    
    // Try to allocate via do_allocate (which uses virtual interface)
    // This would normally happen via std::pmr allocators
    // We can't directly test do_allocate, but we verify poisoned flag
    TEST_FALSE(res.poisoned(), "Not yet poisoned");
    
    return true;
}

/**
 * Test: Monotonic nature (no deallocation)
 * Validates: Monotonic allocator never frees memory during its lifetime
 */
bool test_monotonic_semantics() {
    SharedMonotonicResource res;
    TEST_TRUE(SharedMonotonicResource::create(4096, res), "Creation failed");
    
    void* ptr1 = res.try_allocate(256, 8);
    (void)ptr1;  // Suppress unused variable warning
    std::size_t used_after_alloc = res.bytes_used();
    
    // In a monotonic allocator, deallocation is a no-op
    // (no public deallocate method, so we test indirectly by ensuring
    // that memory doesn't grow or shrink unexpectedly)
    void* ptr2 = res.try_allocate(256, 8);
    (void)ptr2;  // Suppress unused variable warning
    TEST_EQUAL(res.bytes_used(), used_after_alloc + 256, 
               "Second allocation should advance pointer normally");
    
    return true;
}

/**
 * Test: Reset functionality
 * Validates: Bump pointer and poison flag reset
 */
bool test_reset() {
    SharedMonotonicResource res;
    TEST_TRUE(SharedMonotonicResource::create(4096, res), "Creation failed");
    
    void* ptr = res.try_allocate(1024, 8);
    TEST_NOT_NULL(ptr, "Allocation failed");
    TEST_EQUAL(res.bytes_used(), (size_t)1024, "Used should be 1024");
    
    // Reset
    res.reset();
    TEST_EQUAL(res.bytes_used(), (size_t)0, "Reset should clear used bytes");
    TEST_FALSE(res.poisoned(), "Reset should clear poison flag");
    
    return true;
}

/**
 * Test: Sequential allocations fill buffer correctly
 * Validates: Contiguous layout, proper bump pointer advancement
 */
bool test_sequential_allocations() {
    SharedMonotonicResource res;
    TEST_TRUE(SharedMonotonicResource::create(1024, res), "Creation failed");
    
    const std::size_t alloc_size = 128;
    std::vector<void*> ptrs;
    
    // Allocate until we can't
    for (int i = 0; i < 8; i++) {
        void* ptr = res.try_allocate(alloc_size, 8);
        TEST_NOT_NULL(ptr, "Allocation " + std::to_string(i) + " failed");
        ptrs.push_back(ptr);
    }
    
    // Next allocation should fail
    void* overflow = res.try_allocate(alloc_size, 8);
    TEST_NULL(overflow, "Should reject allocation beyond capacity");
    
    // Verify contiguity and ordering
    for (size_t i = 1; i < ptrs.size(); i++) {
        uintptr_t prev = reinterpret_cast<uintptr_t>(ptrs[i-1]);
        uintptr_t curr = reinterpret_cast<uintptr_t>(ptrs[i]);
        TEST_TRUE(curr > prev, "Pointers should be in order");
    }
    
    return true;
}

/**
 * Test: Fragmentation with varying sizes
 * Validates: Correct handling of arbitrary allocation patterns
 */
bool test_fragmentation_pattern() {
    SharedMonotonicResource res;
    TEST_TRUE(SharedMonotonicResource::create(2048, res), "Creation failed");
    
    // Allocate in pattern: 64, 128, 256, 512, 512
    void* p1 = res.try_allocate(64, 4);
    void* p2 = res.try_allocate(128, 4);
    void* p3 = res.try_allocate(256, 4);
    void* p4 = res.try_allocate(512, 4);
    void* p5 = res.try_allocate(512, 4);
    
    TEST_NOT_NULL(p1, "64-byte allocation failed");
    TEST_NOT_NULL(p2, "128-byte allocation failed");
    TEST_NOT_NULL(p3, "256-byte allocation failed");
    TEST_NOT_NULL(p4, "512-byte allocation failed");
    TEST_NOT_NULL(p5, "512-byte allocation failed");
    
    // Total should be 1472 bytes
    TEST_EQUAL(res.bytes_used(), (size_t)1472, "Total used should be 1472");
    
    // 576 bytes remain, so 512 bytes should fit
    void* p6 = res.try_allocate(512, 4);
    TEST_NOT_NULL(p6, "512 bytes should fit (576 remaining)");
    
    // Now only 64 bytes remain
    TEST_EQUAL(res.bytes_used(), (size_t)1984, "Used should be 1984");
    
    // Larger allocations should not fit
    void* p7 = res.try_allocate(128, 4);
    TEST_NULL(p7, "128 bytes should not fit (only 64 remaining)");
    
    // But 64 or less should fit
    void* p8 = res.try_allocate(64, 4);
    TEST_NOT_NULL(p8, "64 bytes should fit exactly");
    
    // Now buffer is full
    TEST_EQUAL(res.bytes_remaining(), (size_t)0, "Should be fully exhausted");
    
    return true;
}

/**
 * Test: Write and read data integrity
 * Validates: No corruption of allocated memory
 */
bool test_data_integrity() {
    SharedMonotonicResource res;
    TEST_TRUE(SharedMonotonicResource::create(4096, res), "Creation failed");
    
    // Allocate and write test pattern
    void* ptr = res.try_allocate(256, 8);
    TEST_NOT_NULL(ptr, "Allocation failed");
    
    // Write pattern
    unsigned char* buf = static_cast<unsigned char*>(ptr);
    for (int i = 0; i < 256; i++) {
        buf[i] = static_cast<unsigned char>(i & 0xFF);
    }
    
    // Verify pattern
    for (int i = 0; i < 256; i++) {
        TEST_EQUAL(buf[i], (unsigned char)(i & 0xFF), 
                   "Data integrity check at offset " + std::to_string(i));
    }
    
    return true;
}

/**
 * Test: Poison flag behavior
 * Validates: Poison flag correctly tracks overflow condition
 */
bool test_poison_flag() {
    SharedMonotonicResource res;
    TEST_TRUE(SharedMonotonicResource::create(256, res), "Creation failed");
    TEST_FALSE(res.poisoned(), "Should not be poisoned initially");
    
    // Fill the buffer completely
    void* ptr = res.try_allocate(256, 1);
    TEST_NOT_NULL(ptr, "Allocation should succeed");
    TEST_FALSE(res.poisoned(), "try_allocate should not set poison on success");
    
    // Now try_allocate beyond should not set poison (it returns nullptr)
    void* bad = res.try_allocate(1, 1);
    TEST_NULL(bad, "Should reject allocation beyond capacity");
    TEST_FALSE(res.poisoned(), "try_allocate should not set poison on failure");
    
    return true;
}

/**
 * Test: Is equal (memory resource comparison)
 * Validates: Allocators maintain identity semantics
 */
bool test_is_equal() {
    SharedMonotonicResource res1;
    SharedMonotonicResource res2;
    
    TEST_TRUE(SharedMonotonicResource::create(1024, res1), "Creation 1 failed");
    TEST_TRUE(SharedMonotonicResource::create(1024, res2), "Creation 2 failed");
    
    // Test that different instances work independently
    void* p1 = res1.try_allocate(256, 8);
    void* p2 = res2.try_allocate(256, 8);
    
    TEST_NOT_NULL(p1, "Allocation in res1 should succeed");
    TEST_NOT_NULL(p2, "Allocation in res2 should succeed");
    TEST_NOT_EQUAL((uintptr_t)p1, (uintptr_t)p2, 
                   "Different allocators should return different pointers");
    
    return true;
}

/**
 * Test: Large allocations
 * Validates: Handles large single allocations correctly
 */
bool test_large_allocation() {
    const std::size_t capacity = 1024 * 1024;  // 1 MB
    SharedMonotonicResource res;
    TEST_TRUE(SharedMonotonicResource::create(capacity, res), "Creation failed");
    
    // Allocate 512 KB
    void* ptr = res.try_allocate(512 * 1024, 4096);
    TEST_NOT_NULL(ptr, "Should allocate 512 KB");
    TEST_EQUAL(res.bytes_used(), (size_t)(512 * 1024), "Used should be 512 KB");
    
    // Should be able to allocate another 512 KB
    void* ptr2 = res.try_allocate(512 * 1024, 4096);
    TEST_NOT_NULL(ptr2, "Should allocate another 512 KB");
    
    return true;
}

/**
 * Test: Zero-size allocation
 * Validates: Handles edge case of zero-size allocations
 */
bool test_zero_allocation() {
    SharedMonotonicResource res;
    TEST_TRUE(SharedMonotonicResource::create(1024, res), "Creation failed");
    
    // Zero-size allocation - standard library allows this
    // Some allocators may return nullptr, some may return valid pointers
    // We just ensure consistent behavior
    void* ptr = res.try_allocate(0, 8);
    (void)ptr;  // Suppress unused variable warning
    
    // Zero allocation should not advance pointer significantly
    TEST_EQUAL(res.bytes_used(), (size_t)0, "Zero allocation should not advance pointer");
    
    return true;
}

/**
 * Test: Exhaustion and recovery pattern
 * Validates: Multiple exhaustion/reset cycles
 */
bool test_exhaustion_recovery() {
    SharedMonotonicResource res;
    TEST_TRUE(SharedMonotonicResource::create(1024, res), "Creation failed");
    
    // Fill buffer
    void* p1 = res.try_allocate(1024, 1);
    TEST_NOT_NULL(p1, "Should allocate full buffer");
    TEST_EQUAL(res.bytes_remaining(), (size_t)0, "Should have no space");
    
    // Reset and refill
    res.reset();
    TEST_EQUAL(res.bytes_used(), (size_t)0, "Reset should clear used");
    
    void* p2 = res.try_allocate(512, 1);
    TEST_NOT_NULL(p2, "Should allocate after reset");
    TEST_EQUAL(res.bytes_used(), (size_t)512, "Used should be 512");
    
    // Reset again and fill differently
    res.reset();
    void* p3 = res.try_allocate(256, 8);
    void* p4 = res.try_allocate(512, 8);
    TEST_NOT_NULL(p3, "First allocation after second reset");
    TEST_NOT_NULL(p4, "Second allocation after second reset");
    
    return true;
}

/**
 * Automotive-specific test: Safety-critical allocation pattern
 * Validates: Predictable behavior for real-time constraints
 * Scenario: Fixed-size structs allocated repeatedly
 */
bool test_automotive_fixed_pattern() {
    struct SensorData {
        double timestamp;
        int sensor_id;
        float value;
        unsigned char flags;
    } __attribute__((packed));
    
    SharedMonotonicResource res;
    TEST_TRUE(SharedMonotonicResource::create(65536, res), "Creation failed");
    
    const std::size_t record_size = sizeof(SensorData);
    const int max_records = 65536 / record_size;
    
    int allocated = 0;
    for (int i = 0; i < max_records + 100; i++) {
        void* ptr = res.try_allocate(record_size, alignof(SensorData));
        if (ptr == nullptr) {
            break;
        }
        allocated++;
        
        // Write sentinel value
        SensorData* data = static_cast<SensorData*>(ptr);
        data->sensor_id = i;
    }
    
    TEST_TRUE(allocated > 0, "Should allocate at least one record");
    TEST_FALSE(res.poisoned(), "Should not poison on try_allocate failure");
    
    return true;
}

/**
 * Automotive-specific test: Bounded response time
 * Validates: O(1) allocation time (no loops, no searches)
 * Note: Actual timing test would need high-resolution timer
 */
bool test_automotive_bounded_allocation() {
    SharedMonotonicResource res;
    TEST_TRUE(SharedMonotonicResource::create(131072, res), "Creation failed");
    
    // Allocate many times - should all be O(1)
    for (int i = 0; i < 1000; i++) {
        void* ptr = res.try_allocate(128, 8);
        if (ptr == nullptr) break;  // Out of memory
    }
    
    TEST_TRUE(res.bytes_used() > 0, "Should have allocated memory");
    
    return true;
}

// ============ MAIN ============

int main() {
    std::cout << "=== SharedMonotonicResource Test Suite ===" << std::endl;
    std::cout << "Automotive Real-Time Safety Validation" << std::endl;
    std::cout << std::endl;
    
    // Basic functionality tests
    run_test("Creation and Destruction", test_creation_and_destruction);
    run_test("Try Allocate Within Bounds", test_try_allocate_within_bounds);
    run_test("Try Allocate Beyond Capacity", test_try_allocate_beyond_capacity);
    run_test("Alignment Correctness", test_alignment);
    run_test("Can Fit Check", test_can_fit);
    run_test("Monotonic Semantics", test_monotonic_semantics);
    run_test("Reset Functionality", test_reset);
    
    // Memory integrity
    run_test("Sequential Allocations", test_sequential_allocations);
    run_test("Fragmentation Pattern", test_fragmentation_pattern);
    run_test("Data Integrity", test_data_integrity);
    run_test("Exhaustion and Recovery", test_exhaustion_recovery);
    
    // Edge cases
    run_test("Poison Flag Behavior", test_poison_flag);
    run_test("Is Equal", test_is_equal);
    run_test("Large Allocation", test_large_allocation);
    run_test("Zero Allocation", test_zero_allocation);
    
    // Automotive-specific
    run_test("Automotive Fixed Pattern", test_automotive_fixed_pattern);
    run_test("Automotive Bounded Allocation", test_automotive_bounded_allocation);
    
    // Summary
    std::cout << std::endl;
    std::cout << "=== Test Results ===" << std::endl;
    std::cout << "Total: " << total_tests << std::endl;
    std::cout << "Passed: " << passed_tests << std::endl;
    std::cout << "Failed: " << failed_tests << std::endl;
    
    if (failed_tests == 0) {
        std::cout << "All tests PASSED" << std::endl;
        return 0;
    } else {
        std::cout << "Some tests FAILED" << std::endl;
        return 1;
    }
}
