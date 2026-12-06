#pragma once

#include <array>

namespace arpe
{
class SeedHistory
{
public:
    static constexpr int kCapacity = 32;

    void push(int seed) noexcept;
    int size() const noexcept { return count; }
    int at(int index) const noexcept;

private:
    std::array<int, kCapacity> seeds{};
    int count = 0;
};
}
