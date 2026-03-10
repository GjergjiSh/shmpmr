#ifndef SHARED_MONOTONIC_RESOURCE_HPP
#define SHARED_MONOTONIC_RESOURCE_HPP

#include <memory_resource>
#include <cstddef>

/**
 * SharedMonotonicResource — a std::pmr::memory_resource backed by mmap-based
 * shared memory, with deterministic OOM handling via a poison flag and scratch buffer.
 */
class SharedMonotonicResource : public std::pmr::memory_resource {
public:
    SharedMonotonicResource() = default;
    ~SharedMonotonicResource() override;

    // Non-copyable, non-movable
    SharedMonotonicResource(const SharedMonotonicResource&)            = delete;
    SharedMonotonicResource& operator=(const SharedMonotonicResource&) = delete;

    /**
     * Initialize with an existing buffer (for named shared memory scenarios).
     * The caller remains responsible for unmapping/closing the buffer.
     * @param buf      Pointer to existing buffer
     * @param capacity Size of buffer
     * @return         true on success, false if already initialized
     */
    [[nodiscard]]
    bool attach(void* buf, std::size_t capacity) noexcept;

    /**
     * Factory method — allocates mmap-backed shared memory via MAP_SHARED | MAP_ANONYMOUS.
     * @param capacity   Size in bytes to allocate
     * @param out        Reference to object to initialize
     * @return           true on success, false on mmap failure (never throws)
     */
    [[nodiscard]]
    static bool create(std::size_t capacity, SharedMonotonicResource& out) noexcept;

    // ========== Status queries ==========

    /**
     * Returns true if an allocation failed and fell back to scratch buffer.
     * Once set, persists until reset().
     */
    bool        poisoned()        const noexcept;

    /** Bytes allocated so far */
    std::size_t bytes_used()      const noexcept;

    /** Bytes available */
    std::size_t bytes_remaining() const noexcept;

    /** Returns the base address of the mmap region (or nullptr if not created) */
    void*       base()            const noexcept;

    // ========== Allocation API ==========

    /**
     * Safe pre-flight allocation check. Aligns and bumps allocation if space exists.
     * @return  Pointer to aligned storage, or nullptr if allocation would fail.
     *          Does NOT set poisoned_ on failure.
     */
    [[nodiscard]]
    void* try_allocate(std::size_t bytes, std::size_t alignment) noexcept;

    /**
     * Dry-run check: would an allocation of bytes with given alignment fit?
     * Does not advance used_, does not set poisoned_.
     */
    [[nodiscard]]
    bool can_fit(std::size_t bytes,
                 std::size_t alignment = alignof(std::max_align_t)) const noexcept;

    /**
     * Rewind bump pointer and clear poison flag.
     * Invalidates all prior allocations.
     */
    void reset() noexcept;

protected:
    // ========== std::pmr::memory_resource virtual interface ==========

    /**
     * Allocate or return scratch buffer on OOM (sets poisoned_).
     * Never throws.
     */
    void* do_allocate(std::size_t bytes, std::size_t alignment) override;

    /**
     * No-op (monotonic allocator).
     */
    void do_deallocate(void*, std::size_t, std::size_t) noexcept override;

    /**
     * Compare equality with another memory_resource.
     */
    bool do_is_equal(const memory_resource& other) const noexcept override;

private:
    char*       buf_      = nullptr;
    std::size_t capacity_ = 0;
    std::size_t used_     = 0;
    bool        poisoned_ = false;
    bool        scratch_used_ = false;  // Prevents scratch buffer reuse on repeated OOM

    // Overflow scratch buffer — returned once on OOM instead of throwing.
    // Sized for the largest rb-tree node overhead on any supported platform.
    // WARNING: If returned and then another OOM occurs, subsequent allocations
    // will fail (poisoned_ is set but no pointer returned) until reset() is called.
    // This is by design: scratch buffer is a one-time emergency escape hatch,
    // not a fallback for repeated OOM. Callers must check poisoned() immediately.
    alignas(std::max_align_t) char scratch_[256] = {};
};

#endif // SHARED_MONOTONIC_RESOURCE_HPP
