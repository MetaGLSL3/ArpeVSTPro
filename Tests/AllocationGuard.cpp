#include "AllocationGuard.h"

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <malloc.h>
#include <new>

namespace
{
thread_local int guardDepth = 0;
thread_local std::size_t guardedAllocations = 0;
std::atomic<std::int64_t> liveHeapBytes{0};
constexpr std::size_t kNoOffset = 0;

void* counted(void* memory) noexcept
{
    if (memory != nullptr)
        liveHeapBytes += static_cast<std::int64_t>(_msize(memory));
    return memory;
}

void* countedAligned(void* memory, std::align_val_t alignment) noexcept
{
    if (memory != nullptr)
        liveHeapBytes += static_cast<std::int64_t>(
            _aligned_msize(memory, static_cast<std::size_t>(alignment), kNoOffset));
    return memory;
}

void release(void* memory) noexcept
{
    if (memory == nullptr)
        return;
    liveHeapBytes -= static_cast<std::int64_t>(_msize(memory));
    std::free(memory);
}

void releaseAligned(void* memory, std::align_val_t alignment) noexcept
{
    if (memory == nullptr)
        return;
    liveHeapBytes -= static_cast<std::int64_t>(_aligned_msize(memory, static_cast<std::size_t>(alignment), kNoOffset));
    _aligned_free(memory);
}

void noteAllocation() noexcept
{
    if (guardDepth > 0)
        ++guardedAllocations;
}

void* allocate(std::size_t size)
{
    noteAllocation();
    if (void* memory = counted(std::malloc(size == 0 ? 1 : size)))
        return memory;
    throw std::bad_alloc{};
}

void* allocateAligned(std::size_t size, std::align_val_t alignment)
{
    noteAllocation();
    if (void* memory = countedAligned(_aligned_malloc(size == 0 ? 1 : size, static_cast<std::size_t>(alignment)),
                                      alignment))
        return memory;
    throw std::bad_alloc{};
}

void* allocateNoThrow(std::size_t size) noexcept
{
    noteAllocation();
    return counted(std::malloc(size == 0 ? 1 : size));
}

void* allocateAlignedNoThrow(std::size_t size, std::align_val_t alignment) noexcept
{
    noteAllocation();
    return countedAligned(_aligned_malloc(size == 0 ? 1 : size, static_cast<std::size_t>(alignment)), alignment);
}
}

namespace arpe::testing
{
AllocationGuard::AllocationGuard() noexcept
{
    ++guardDepth;
}

AllocationGuard::~AllocationGuard()
{
    --guardDepth;
}

std::size_t AllocationGuard::allocations() noexcept
{
    return guardedAllocations;
}

std::int64_t AllocationGuard::liveBytes() noexcept
{
    return liveHeapBytes.load();
}

void AllocationGuard::resetCount() noexcept
{
    guardedAllocations = 0;
}
}

void* operator new(std::size_t size)
{
    return allocate(size);
}

void* operator new[](std::size_t size)
{
    return allocate(size);
}

void* operator new(std::size_t size, const std::nothrow_t&) noexcept
{
    return allocateNoThrow(size);
}

void* operator new[](std::size_t size, const std::nothrow_t&) noexcept
{
    return allocateNoThrow(size);
}

void* operator new(std::size_t size, std::align_val_t alignment)
{
    return allocateAligned(size, alignment);
}

void* operator new[](std::size_t size, std::align_val_t alignment)
{
    return allocateAligned(size, alignment);
}

void* operator new(std::size_t size, std::align_val_t alignment, const std::nothrow_t&) noexcept
{
    return allocateAlignedNoThrow(size, alignment);
}

void* operator new[](std::size_t size, std::align_val_t alignment, const std::nothrow_t&) noexcept
{
    return allocateAlignedNoThrow(size, alignment);
}

void operator delete(void* memory) noexcept
{
    release(memory);
}

void operator delete[](void* memory) noexcept
{
    release(memory);
}

void operator delete(void* memory, std::size_t) noexcept
{
    release(memory);
}

void operator delete[](void* memory, std::size_t) noexcept
{
    release(memory);
}

void operator delete(void* memory, const std::nothrow_t&) noexcept
{
    release(memory);
}

void operator delete[](void* memory, const std::nothrow_t&) noexcept
{
    release(memory);
}

void operator delete(void* memory, std::align_val_t alignment) noexcept
{
    releaseAligned(memory, alignment);
}

void operator delete[](void* memory, std::align_val_t alignment) noexcept
{
    releaseAligned(memory, alignment);
}

void operator delete(void* memory, std::size_t, std::align_val_t alignment) noexcept
{
    releaseAligned(memory, alignment);
}

void operator delete[](void* memory, std::size_t, std::align_val_t alignment) noexcept
{
    releaseAligned(memory, alignment);
}

void operator delete(void* memory, std::align_val_t alignment, const std::nothrow_t&) noexcept
{
    releaseAligned(memory, alignment);
}

void operator delete[](void* memory, std::align_val_t alignment, const std::nothrow_t&) noexcept
{
    releaseAligned(memory, alignment);
}
