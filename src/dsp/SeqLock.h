#pragma once
// Single-writer (message thread) / single-reader (audio thread) box for a
// trivially copyable value. The reader never blocks and never allocates: it
// copies the value and retries on the next call if a write was in progress.

#include <atomic>
#include <cstring>
#include <type_traits>

namespace mellonie::dsp
{
template <typename T>
class SeqLockBox
{
    static_assert (std::is_trivially_copyable_v<T>);

public:
    /** Writer (message thread). */
    void write (const T& v) noexcept
    {
        const auto s = seq.load (std::memory_order_relaxed);
        seq.store (s + 1, std::memory_order_relaxed); // odd = writing
        std::atomic_thread_fence (std::memory_order_release);
        std::memcpy (&value, &v, sizeof (T));
        std::atomic_thread_fence (std::memory_order_release);
        seq.store (s + 2, std::memory_order_release);
    }

    /** Reader: if a new version is available, copies it into `out` and returns true. */
    bool readIfChanged (T& out, unsigned& lastSeen) const noexcept
    {
        const auto s1 = seq.load (std::memory_order_acquire);
        if (s1 == lastSeen || (s1 & 1u) != 0u)
            return false;
        T tmp;
        std::memcpy (&tmp, &value, sizeof (T));
        std::atomic_thread_fence (std::memory_order_acquire);
        if (seq.load (std::memory_order_relaxed) != s1)
            return false; // torn read; try again next time
        out = tmp;
        lastSeen = s1;
        return true;
    }

    unsigned version() const noexcept { return seq.load (std::memory_order_acquire); }

private:
    std::atomic<unsigned> seq { 0 };
    T value {};
};
} // namespace mellonie::dsp
