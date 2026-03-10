#include "SharedMonotonicResource.hpp"
#include <sys/mman.h>
#include <cstring>
#include <algorithm>

SharedMonotonicResource::~SharedMonotonicResource() {
    if (buf_ != nullptr) {
        // munmap may return -1 on error, but we can't do much about it in dtor.
        // Ignore the result to maintain nothrow semantics.
        ::munmap(buf_, capacity_);
        buf_ = nullptr;
    }
}

bool SharedMonotonicResource::attach(void* buf, std::size_t capacity) noexcept {
    if (buf_ != nullptr) {
        // Already initialized
        return false;
    }
    
    if (buf == nullptr || capacity == 0) {
        return false;
    }
    
    buf_      = static_cast<char*>(buf);
    capacity_ = capacity;
    used_     = 0;
    poisoned_ = false;
    scratch_used_ = false;
    
    return true;
}

bool SharedMonotonicResource::create(std::size_t capacity,
                                     SharedMonotonicResource& out) noexcept {
    // Clear the output object first
    out.buf_      = nullptr;
    out.capacity_ = 0;
    out.used_     = 0;
    out.poisoned_ = false;
    out.scratch_used_ = false;

    // Use mmap with MAP_SHARED|MAP_ANONYMOUS for shared memory
    void* ptr = ::mmap(nullptr, capacity, PROT_READ | PROT_WRITE,
                       MAP_SHARED | MAP_ANONYMOUS, -1, 0);

    if (ptr == MAP_FAILED) {
        return false;  // mmap failed
    }

    out.buf_      = static_cast<char*>(ptr);
    out.capacity_ = capacity;
    out.used_     = 0;
    out.poisoned_ = false;
    out.scratch_used_ = false;

    return true;
}

bool SharedMonotonicResource::poisoned() const noexcept {
    return poisoned_;
}

std::size_t SharedMonotonicResource::bytes_used() const noexcept {
    return used_;
}

std::size_t SharedMonotonicResource::bytes_remaining() const noexcept {
    return (used_ < capacity_) ? (capacity_ - used_) : 0;
}

void* SharedMonotonicResource::base() const noexcept {
    return buf_;
}

void* SharedMonotonicResource::try_allocate(std::size_t bytes,
                                             std::size_t alignment) noexcept {
    if (buf_ == nullptr) {
        return nullptr;
    }

    // Dry-run: compute what the alignment would be
    void* ptr = static_cast<void*>(buf_ + used_);
    std::size_t space = bytes_remaining();

    if (std::align(alignment, bytes, ptr, space) == nullptr) {
        return nullptr;  // Won't fit; don't set poisoned_
    }

    // Calculate the new used size
    std::size_t offset = static_cast<char*>(ptr) - buf_;
    
    // Check for integer overflow before advancing
    if (offset > capacity_ || bytes > capacity_ - offset) {
        return nullptr;  // Would overflow; don't set poisoned_
    }
    
    std::size_t new_used = offset + bytes;

    // Actually advance
    used_ = new_used;
    return ptr;
}

bool SharedMonotonicResource::can_fit(std::size_t bytes,
                                      std::size_t alignment) const noexcept {
    if (buf_ == nullptr) {
        return false;
    }

    // Dry-run the alignment math without modifying state
    void* ptr = static_cast<void*>(buf_ + used_);
    std::size_t space = bytes_remaining();

    return std::align(alignment, bytes, ptr, space) != nullptr;
}

void SharedMonotonicResource::reset() noexcept {
    // Lock if synchronization is enabled
    if (synchronized_) {
        pthread_mutex_lock(&mutex_);
    }
    
    // Call destructors in LIFO order (most recent first)
    while (!destructors_.empty()) {
        try {
            destructors_.back()();
        } catch (...) {
            // Suppress any exceptions during destruction in noexcept context
        }
        destructors_.pop_back();
    }
    
    used_     = 0;
    poisoned_ = false;
    scratch_used_ = false;  // Allow scratch buffer to be used again after reset
    
    if (synchronized_) {
        pthread_mutex_unlock(&mutex_);
    }
    // Don't munmap or deallocate; just rewind the pointer
}

bool SharedMonotonicResource::enable_process_shared_sync() noexcept {
    if (synchronized_) {
        return false;  // Already enabled
    }

    pthread_mutexattr_t attr;
    if (pthread_mutexattr_init(&attr) != 0) {
        return false;
    }

    // Set the mutex to be shared across processes
    if (pthread_mutexattr_setpshared(&attr, PTHREAD_PROCESS_SHARED) != 0) {
        pthread_mutexattr_destroy(&attr);
        return false;
    }

    // Create a new mutex with process-shared attribute
    if (pthread_mutex_init(&mutex_, &attr) != 0) {
        pthread_mutexattr_destroy(&attr);
        return false;
    }

    pthread_mutexattr_destroy(&attr);
    synchronized_ = true;
    return true;
}

bool SharedMonotonicResource::lock() noexcept {
    if (!synchronized_) {
        return true;  // No-op if synchronization not enabled
    }

    int ret = pthread_mutex_lock(&mutex_);
    return ret == 0;
}

bool SharedMonotonicResource::unlock() noexcept {
    if (!synchronized_) {
        return true;  // No-op if synchronization not enabled
    }

    int ret = pthread_mutex_unlock(&mutex_);
    return ret == 0;
}

bool SharedMonotonicResource::register_destructor(DestructorCallback callback) noexcept {
    try {
        destructors_.push_back(callback);
        return true;
    } catch (...) {
        return false;  // Failed to register destructor
    }
}

std::size_t SharedMonotonicResource::pending_destructors() const noexcept {
    return destructors_.size();
}

void* SharedMonotonicResource::try_allocate_locked(std::size_t bytes,
                                                    std::size_t alignment) noexcept {
    if (!synchronized_) {
        // If no synchronization, just do a regular try_allocate
        return try_allocate(bytes, alignment);
    }

    if (!lock()) {
        return nullptr;  // Failed to acquire lock
    }

    // Check and allocate atomically under lock
    void* result = nullptr;
    if (can_fit(bytes, alignment)) {
        result = try_allocate(bytes, alignment);
    }

    unlock();
    return result;
}

void* SharedMonotonicResource::do_allocate(std::size_t bytes,
                                           std::size_t alignment) {
    if (buf_ == nullptr) {
        poisoned_ = true;
        scratch_used_ = true;
        return static_cast<void*>(scratch_);
    }

    // Attempt to allocate with alignment
    void* ptr = static_cast<void*>(buf_ + used_);
    std::size_t space = bytes_remaining();

    if (std::align(alignment, bytes, ptr, space) == nullptr) {
        // OOM: set poison flag
        poisoned_ = true;
        // Return scratch buffer only if it hasn't been used yet
        if (!scratch_used_) {
            scratch_used_ = true;
            return static_cast<void*>(scratch_);
        }
        // Scratch buffer already used; return nullptr or scratch anyway
        // (container tries to handle nullptr gracefully if possible)
        return nullptr;
    }

    // Calculate the new used size
    std::size_t offset = static_cast<char*>(ptr) - buf_;
    
    // Check for integer overflow before advancing
    if (offset > capacity_ || bytes > capacity_ - offset) {
        poisoned_ = true;
        if (!scratch_used_) {
            scratch_used_ = true;
            return static_cast<void*>(scratch_);
        }
        return nullptr;
    }
    
    std::size_t new_used = offset + bytes;

    // Advance the bump pointer
    used_ = new_used;
    return ptr;
}

void SharedMonotonicResource::do_deallocate(void*, std::size_t,
                                            std::size_t) noexcept {
    // No-op: monotonic allocator doesn't deallocate individual blocks
}

bool SharedMonotonicResource::do_is_equal(
    const memory_resource& other) const noexcept {
    // Two SharedMonotonicResource instances are equal if they are the same object
    return this == &other;
}
