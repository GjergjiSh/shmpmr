#include "SharedMonotonicResource.hpp"
#include "pmr_types.hpp"
#include <iostream>
#include <cassert>

/**
 * Safe insertion template: checks if allocation would fit before attempting.
 * Validates that we have sufficient space for:
 * - The string value (with alignment)
 * - The RB-tree map node structure
 * - A conservative safety margin for internal operations
 * 
 * @param map    The map to insert into
 * @param res    The SharedMonotonicResource backing the allocator
 * @param key    The key to insert
 * @param value  The value to insert (must be pre-validated by caller)
 * @return       true if insertion succeeded, false if it would not fit
 */
template<typename K, typename V>
bool safe_insert(map<K, V>& map,
                 SharedMonotonicResource& res,
                 const K& key,
                 const V& value) noexcept {
    // Conservative safety margin for RB-tree rebalancing and allocator overhead
    // Accounts for: node structure, string metadata, alignment padding
    constexpr std::size_t SAFETY_MARGIN = 512;
    
    if (res.poisoned() || res.bytes_remaining() <= SAFETY_MARGIN) {
        return false;
    }

    // Attempt insertion
    auto [it, inserted] = map.emplace(key, value);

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

    // Use the SharedMonotonicResource directly as the allocator
    map<int, string> entries(&res);

    // Insert entries until safe_insert returns false
    int count = 0;
    for (int i = 0; ; ++i) {
        // Conservative minimum to ensure safe string construction
        // Accounts for: string prefix, string buffer, map node overhead, alignment padding
        constexpr std::size_t MIN_REQUIRED = 1024;
        
        if (res.poisoned() || res.bytes_remaining() <= MIN_REQUIRED) {
            break;
        }
        
        // Now safe to construct the value
        string value(&res);
        value = "value_";
        
        // Check for OOM after assignment
        if (res.poisoned()) {
            break;  // String assignment failed
        }
        
        value.append(std::to_string(i).c_str());
        
        // Check for OOM after append
        if (res.poisoned()) {
            break;  // String append failed
        }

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
