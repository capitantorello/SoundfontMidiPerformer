#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <mutex>

namespace sint {

// Coda a produttori multipli / consumatore singolo. N deve essere una potenza di 2.
// Il push è serializzato con mutex (i callback MIDI sono a bassa frequenza);
// il pop resta lock-free lato consumatore.
template <typename T, std::size_t N>
class MpscQueue {
    static_assert((N & (N - 1)) == 0, "N deve essere una potenza di 2");

public:
    bool push(const T& value) {
        std::lock_guard<std::mutex> lock(pushMutex_);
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
    std::mutex pushMutex_;
};

}  // namespace sint
