#pragma once

#include <array>
#include <atomic>
#include <cstddef>

namespace sint {

// Coda lock-free a produttore singolo / consumatore singolo. N deve essere una potenza di 2.
template <typename T, std::size_t N>
class SpscQueue {
    static_assert((N & (N - 1)) == 0, "N deve essere una potenza di 2");

public:
    bool push(const T& value) {
        const std::size_t h = head_.load(std::memory_order_relaxed);
        const std::size_t t = tail_.load(std::memory_order_acquire);
        if (((h + 1) & (N - 1)) == t) return false;
        buffer_[h] = value;
        head_.store((h + 1) & (N - 1), std::memory_order_release);
        return true;
    }

    bool pop(T& value) {
        const std::size_t t = tail_.load(std::memory_order_relaxed);
        const std::size_t h = head_.load(std::memory_order_acquire);
        if (t == h) return false;
        value = buffer_[t];
        tail_.store((t + 1) & (N - 1), std::memory_order_release);
        return true;
    }

    bool empty() const {
        return head_.load(std::memory_order_acquire) == tail_.load(std::memory_order_acquire);
    }

private:
    std::array<T, N> buffer_{};
    std::atomic<std::size_t> head_{0};
    std::atomic<std::size_t> tail_{0};
};

}  // namespace sint
