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

bool SharedMonotonicResource::create(std::size_t capacity,
                                     SharedMonotonicResource& out) noexcept {
    // Clear the output object first
    out.buf_      = nullptr;
    out.capacity_ = 0;
    out.used_     = 0;
    out.poisoned_ = false;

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
    used_     = 0;
    poisoned_ = false;
    // Don't munmap or deallocate; just rewind the pointer
}

void* SharedMonotonicResource::do_allocate(std::size_t bytes,
                                           std::size_t alignment) {
    if (buf_ == nullptr) {
        poisoned_ = true;
        return static_cast<void*>(scratch_);
    }

    // Attempt to allocate with alignment
    void* ptr = static_cast<void*>(buf_ + used_);
    std::size_t space = bytes_remaining();

    if (std::align(alignment, bytes, ptr, space) == nullptr) {
        // OOM: set poison flag and return scratch buffer
        poisoned_ = true;
        return static_cast<void*>(scratch_);
    }

    // Calculate the new used size
    std::size_t offset = static_cast<char*>(ptr) - buf_;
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
