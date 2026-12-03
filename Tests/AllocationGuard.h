#pragma once

#include <cstddef>

namespace arpe::testing
{
class AllocationGuard
{
public:
    AllocationGuard() noexcept;
    ~AllocationGuard();

    AllocationGuard(const AllocationGuard&) = delete;
    AllocationGuard& operator=(const AllocationGuard&) = delete;

    static std::size_t allocations() noexcept;
    static void resetCount() noexcept;
};
}
