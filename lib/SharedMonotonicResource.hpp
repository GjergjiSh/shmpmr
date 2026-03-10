#ifndef SHARED_MONOTONIC_RESOURCE_HPP
#define SHARED_MONOTONIC_RESOURCE_HPP

#include <memory_resource>
#include <cstddef>
#include <pthread.h>
#include <functional>
#include <vector>

/**
 * SharedMonotonicResource — a std::pmr::memory_resource backed by mmap-based
 * shared memory, with deterministic OOM handling via a poison flag and scratch buffer.
 * 
 * Thread-safety:
 * - By default, NOT thread-safe (single-threaded/single-writer pattern)
 * - Optional process-shared synchronization via enable_process_shared_sync()
 * - When enabled, guards the can_fit() + try_allocate() sequence atomically
 * - Requires callers to link with -lpthread if using shared synchronization
 *
 * Destructor Support:
 * - Track destructors for non-POD types that need cleanup on reset()
 * - Register via register_destructor() helper
 * - Destructors are called in reverse order when reset() is invoked
 * - Destructor list is process-local (not shared across processes)
 */
class SharedMonotonicResource : public std::pmr::memory_resource {
public:
    // Destructor callback: pointer to object to destroy
    using DestructorCallback = std::function<void()>;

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

    // ========== Synchronization API ==========

    /**
     * Enable process-shared synchronization (mutex-based locking).
     * Must be called before any multi-process/multi-threaded access.
     * Initializes an internal pthread_mutex_t with PTHREAD_PROCESS_SHARED attribute.
     * 
     * @return  true on success, false if already enabled or pthread initialization failed
     */
    [[nodiscard]]
    bool enable_process_shared_sync() noexcept;

    /**
     * Check if process-shared synchronization is enabled.
     * @return  true if enable_process_shared_sync() was called successfully
     */
    bool is_synchronized() const noexcept { return synchronized_; }

    /**
     * Acquire the process-shared mutex (if enabled).
     * If synchronization is not enabled, this is a no-op.
     * 
     * @return  true on success or if synchronization is disabled
     *          false if mutex acquisition fails (deadlock detected, etc.)
     */
    bool lock() noexcept;

    /**
     * Release the process-shared mutex (if enabled).
     * If synchronization is not enabled, this is a no-op.
     * 
     * @return  true on success or if synchronization is disabled
     *          false if mutex release fails
     */
    bool unlock() noexcept;

    // ========== Destructor Support API ==========

    /**
     * Register a destructor callback to be invoked on reset().
     * Useful for non-POD types that need cleanup.
     * Callbacks are invoked in LIFO order (most recent first) during reset().
     * 
     * NOTE: This is process-local; destructors are not shared across processes.
     *       Only call this from the process that owns the allocator instance.
     * 
     * @param callback  Function to invoke (typically lambda calling object's destructor)
     * @return true on success, false if callback setup fails
     */
    [[nodiscard]]
    bool register_destructor(DestructorCallback callback) noexcept;

    /**
     * Get the number of registered destructors pending call.
     */
    std::size_t pending_destructors() const noexcept;

    // ========== Allocation API ==========

    /**
     * Safe pre-flight allocation check. Aligns and bumps allocation if space exists.
     * If process-shared sync is enabled, this acquires the lock.
     * NOTE: The caller is responsible for releasing the lock manual unlock() or using try_allocate_locked().
     * 
     * @return  Pointer to aligned storage, or nullptr if allocation would fail.
     *          Does NOT set poisoned_ on failure.
     */
    [[nodiscard]]
    void* try_allocate(std::size_t bytes, std::size_t alignment) noexcept;

    /**
     * Atomic try_allocate with automatic lock management (if synchronization enabled).
     * Combines can_fit() + try_allocate() under a single lock.
     * 
     * @return  Pointer to aligned storage, or nullptr if allocation would fail
     */
    [[nodiscard]]
    void* try_allocate_locked(std::size_t bytes, std::size_t alignment) noexcept;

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
     * Invokes all registered destructors in LIFO order before reset.
     * If synchronization is enabled, acquires the lock.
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
    char*           buf_            = nullptr;
    std::size_t     capacity_       = 0;
    std::size_t     used_           = 0;
    bool            poisoned_       = false;
    bool            scratch_used_   = false;  // Prevents scratch buffer reuse on repeated OOM
    bool            synchronized_   = false;  // Whether process-shared sync is enabled
    pthread_mutex_t mutex_          = PTHREAD_MUTEX_INITIALIZER;

    // Destructor list — process-local, not shared
    // Using std::vector is safe here as it only tracks callbacks in this process's memory
    std::vector<DestructorCallback> destructors_;

    // Overflow scratch buffer — returned once on OOM instead of throwing.
    // Sized for the largest rb-tree node overhead on any supported platform.
    // WARNING: If returned and then another OOM occurs, subsequent allocations
    // will fail (poisoned_ is set but no pointer returned) until reset() is called.
    // This is by design: scratch buffer is a one-time emergency escape hatch,
    // not a fallback for repeated OOM. Callers must check poisoned() immediately.
    alignas(std::max_align_t) char scratch_[256] = {};
};

#endif // SHARED_MONOTONIC_RESOURCE_HPP
