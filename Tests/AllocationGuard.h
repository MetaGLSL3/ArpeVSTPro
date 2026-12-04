#pragma once

#include <cstddef>
#include <cstdint>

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
    static std::int64_t liveBytes() noexcept;
};
}
