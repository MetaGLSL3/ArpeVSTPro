#include "AllocationGuard.h"

#include <cstdlib>
#include <malloc.h>
#include <new>

namespace
{
thread_local int guardDepth = 0;
thread_local std::size_t guardedAllocations = 0;

void noteAllocation() noexcept
{
    if (guardDepth > 0)
        ++guardedAllocations;
}

void* allocate(std::size_t size)
{
    noteAllocation();
    if (void* memory = std::malloc(size == 0 ? 1 : size))
        return memory;
    throw std::bad_alloc{};
}

void* allocateAligned(std::size_t size, std::align_val_t alignment)
{
    noteAllocation();
    if (void* memory = _aligned_malloc(size == 0 ? 1 : size, static_cast<std::size_t>(alignment)))
        return memory;
    throw std::bad_alloc{};
}

void* allocateNoThrow(std::size_t size) noexcept
{
    noteAllocation();
    return std::malloc(size == 0 ? 1 : size);
}

void* allocateAlignedNoThrow(std::size_t size, std::align_val_t alignment) noexcept
{
    noteAllocation();
    return _aligned_malloc(size == 0 ? 1 : size, static_cast<std::size_t>(alignment));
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
    std::free(memory);
}

void operator delete[](void* memory) noexcept
{
    std::free(memory);
}

void operator delete(void* memory, std::size_t) noexcept
{
    std::free(memory);
}

void operator delete[](void* memory, std::size_t) noexcept
{
    std::free(memory);
}

void operator delete(void* memory, const std::nothrow_t&) noexcept
{
    std::free(memory);
}

void operator delete[](void* memory, const std::nothrow_t&) noexcept
{
    std::free(memory);
}

void operator delete(void* memory, std::align_val_t) noexcept
{
    _aligned_free(memory);
}

void operator delete[](void* memory, std::align_val_t) noexcept
{
    _aligned_free(memory);
}

void operator delete(void* memory, std::size_t, std::align_val_t) noexcept
{
    _aligned_free(memory);
}

void operator delete[](void* memory, std::size_t, std::align_val_t) noexcept
{
    _aligned_free(memory);
}

void operator delete(void* memory, std::align_val_t, const std::nothrow_t&) noexcept
{
    _aligned_free(memory);
}

void operator delete[](void* memory, std::align_val_t, const std::nothrow_t&) noexcept
{
    _aligned_free(memory);
}
