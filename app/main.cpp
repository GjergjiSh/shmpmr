#include "SharedMonotonicResource.hpp"
#include <memory_resource>
#include <map>
#include <string>
#include <iostream>
#include <cassert>

// Constant estimate for std::pmr::map node size with rb-tree overhead
constexpr std::size_t NODE_EST = sizeof(int) + sizeof(std::pmr::string) + 5 * sizeof(void*) + 64;

/**
 * Safe insertion template: checks if allocation would fit before attempting.
 * @param map    The pmr::map to insert into
 * @param res    The SharedMonotonicResource backing the allocator
 * @param key    The key to insert
 * @param value  The value to insert
 * @return       true if insertion succeeded, false if it would not fit
 */
template<typename K, typename V>
bool safe_insert(std::pmr::map<K, V>& map,
                 SharedMonotonicResource& res,
                 const K& key,
                 const V& value) noexcept {
    // Pre-flight check: will the node fit?
    if (!res.can_fit(NODE_EST)) {
        return false;
    }

    // Attempt insertion
    auto [it, inserted] = map.emplace(key, value);

    // Last-resort guard: if poisoned, something went wrong
    if (res.poisoned()) {
        return false;  // OOM fallback happened despite pre-flight check
    }

    return inserted;
}

int main() noexcept {
    // Create a 64 KiB shared memory region
    constexpr std::size_t CAPACITY = 64 * 1024;
    SharedMonotonicResource res;

    if (!SharedMonotonicResource::create(CAPACITY, res)) {
        std::cerr << "Error: Failed to create SharedMonotonicResource\n";
        return 1;
    }

    // Create the pmr allocator and map
    std::pmr::monotonic_buffer_resource pmr_res(
        res.base(), res.bytes_remaining(), &res);

    std::pmr::map<int, std::pmr::string> entries(&pmr_res);

    // Insert entries until safe_insert returns false
    int count = 0;
    for (int i = 0; ; ++i) {
        // Build the value string: "value_N"
        std::pmr::string value(&pmr_res);
        value = "value_";
        value.append(std::to_string(i).c_str());

        if (!safe_insert(entries, res, i, value)) {
            break;  // Can't fit more entries
        }
        ++count;
    }

    // Verify no poison flag is set
    assert(!res.poisoned() && "Poison flag should not be set after safe insertions");

    // Report statistics
    std::cout << "Inserted " << count << " entries\n";
    std::cout << "Bytes used: " << res.bytes_used() << " / " << CAPACITY << "\n";

    // Print first 3 entries
    std::cout << "First 3 entries:\n";
    int printed = 0;
    for (const auto& [key, val] : entries) {
        if (printed >= 3) break;
        std::cout << "  [" << key << "] = \"" << val << "\"\n";
        ++printed;
    }

    return 0;
}
