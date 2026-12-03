#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <type_traits>

namespace arpe
{
template <typename T>
class TripleBuffer
{
    static_assert(std::is_trivially_copyable_v<T>);

public:
    T& writeSlot() noexcept { return slots[writeIndex]; }

    void publish() noexcept
    {
        writeIndex = shared.exchange(writeIndex | kFresh, std::memory_order_acq_rel) & kIndexMask;
    }

    bool pull() noexcept
    {
        if ((shared.load(std::memory_order_relaxed) & kFresh) == 0)
            return false;

        readIndex = shared.exchange(readIndex, std::memory_order_acq_rel) & kIndexMask;
        return true;
    }

    const T& readSlot() const noexcept { return slots[readIndex]; }

private:
    static constexpr std::uint32_t kFresh = 4;
    static constexpr std::uint32_t kIndexMask = 3;

    std::array<T, 3> slots{};
    std::uint32_t writeIndex = 0;
    std::uint32_t readIndex = 2;
    std::atomic<std::uint32_t> shared{1};
};
}
