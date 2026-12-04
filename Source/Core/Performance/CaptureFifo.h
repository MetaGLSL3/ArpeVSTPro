#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace arpe
{
struct PlayedNote
{
    double ppq = 0.0;
    std::uint8_t part = 0;
    std::uint8_t channel = 1;
    std::uint8_t note = 0;
    std::uint8_t velocity = 0;
    bool on = false;

    friend bool operator==(const PlayedNote&, const PlayedNote&) = default;
};

class CaptureFifo
{
public:
    static constexpr std::size_t kCapacity = 4096;

    bool push(const PlayedNote& note) noexcept
    {
        const std::size_t written = writeCount.load(std::memory_order_relaxed);
        if (written - readCount.load(std::memory_order_acquire) >= kCapacity)
            return false;
        items[written % kCapacity] = note;
        writeCount.store(written + 1, std::memory_order_release);
        return true;
    }

    template <typename Consumer>
    std::size_t drain(Consumer&& consume)
    {
        const std::size_t written = writeCount.load(std::memory_order_acquire);
        std::size_t read = readCount.load(std::memory_order_relaxed);
        const std::size_t count = written - read;
        for (; read != written; ++read)
            consume(items[read % kCapacity]);
        readCount.store(read, std::memory_order_release);
        return count;
    }

private:
    std::array<PlayedNote, kCapacity> items{};
    std::atomic<std::size_t> writeCount{0};
    std::atomic<std::size_t> readCount{0};
};
}
