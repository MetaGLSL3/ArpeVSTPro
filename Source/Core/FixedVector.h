#pragma once

#include <array>
#include <cstddef>

namespace arpe
{
template <typename T, std::size_t N>
class FixedVector
{
public:
    using value_type = T;
    using iterator = T*;
    using const_iterator = const T*;

    std::size_t size() const noexcept { return count; }

    bool push_back(const T& value) noexcept
    {
        if (count == N)
            return false;

        items[count++] = value;
        return true;
    }

    void clear() noexcept { count = 0; }
    void truncate(std::size_t newSize) noexcept { count = newSize < count ? newSize : count; }

    T& operator[](std::size_t index) noexcept { return items[index]; }
    const T& operator[](std::size_t index) const noexcept { return items[index]; }

    iterator begin() noexcept { return items.data(); }
    iterator end() noexcept { return items.data() + count; }
    const_iterator begin() const noexcept { return items.data(); }
    const_iterator end() const noexcept { return items.data() + count; }

private:
    std::array<T, N> items{};
    std::size_t count = 0;
};
}
