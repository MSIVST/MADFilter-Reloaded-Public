// diagnostics.h — Fixed-size, allocation-free event ring for MADFilter
//
// Records state transitions and decoder statistics so an in-game glitch can
// be explained without attaching a debugger.  Writes are constant-time and
// never allocate, so the ring is safe to update from Transform.

#pragma once

#include <cstddef>
#include <cstdint>

#ifdef _WIN32
#include <windows.h>
#endif

namespace madfilter {

enum DiagCode : uint32_t {
    DIAG_POLICY = 1,
    DIAG_SOURCE_BSA,
    DIAG_SOURCE_GENERIC,
    DIAG_SOURCE_BYTE_CLOCK,
    DIAG_INPUT_FORMAT,
    DIAG_OUTPUT_FORMAT,
    DIAG_SEGMENT,
    DIAG_SEGMENT_RESET,
    DIAG_CONTINUATION,
    DIAG_INPUT_TIMESTAMP,
    DIAG_INPUT_DISCONTINUITY,
    DIAG_FLUSH_BEGIN,
    DIAG_FLUSH_END,
    DIAG_SYNC_ACQUIRED,
    DIAG_SYNC_LOST,
    DIAG_SCAN_EXHAUSTED,
    DIAG_PREROLL_DONE,
    DIAG_DECODED_FORMAT,
    DIAG_DECODE_ERROR,
    DIAG_CONCEAL,
    DIAG_FORMAT_MISMATCH,
    DIAG_CARRY,
    DIAG_CARRY_DRAINED,
    DIAG_UNDERFLOW,
    DIAG_RECEIVE_ERROR,
};

struct DiagEvent {
    uint32_t code;
    uint32_t a;
    uint32_t b;
    uint32_t tick;
};

class DiagRing {
public:
    static constexpr size_t CAPACITY = 1024;

    DiagRing() {
#ifdef _WIN32
        InitializeCriticalSection(&m_lock);
#endif
    }

    ~DiagRing() {
#ifdef _WIN32
        DeleteCriticalSection(&m_lock);
#endif
    }

    DiagRing(const DiagRing&) = delete;
    DiagRing& operator=(const DiagRing&) = delete;

    void clear() {
        LockGuard guard(this);
        m_head = 0;
        m_count = 0;
    }

    void record(uint32_t code, uint32_t a = 0, uint32_t b = 0) {
#ifdef _WIN32
        const uint32_t tick = static_cast<uint32_t>(GetTickCount());
#else
        const uint32_t tick = 0;
#endif
        LockGuard guard(this);
        m_events[m_head] = DiagEvent{code, a, b, tick};
        m_head = (m_head + 1) % CAPACITY;
        if (m_count < CAPACITY) {
            ++m_count;
        }
    }

    size_t size() const {
        LockGuard guard(this);
        return m_count;
    }

    DiagEvent at(size_t index) const {
        LockGuard guard(this);
        if (index >= m_count) {
            return DiagEvent{};
        }
        const size_t start = (m_count == CAPACITY) ? m_head : 0;
        return m_events[(start + index) % CAPACITY];
    }

    size_t snapshot(DiagEvent* out, size_t max_count) const {
        if (!out || max_count == 0) {
            return 0;
        }
        LockGuard guard(this);
        const size_t count = (m_count < max_count) ? m_count : max_count;
        const size_t start = (m_count == CAPACITY) ? m_head : 0;
        for (size_t i = 0; i < count; ++i) {
            out[i] = m_events[(start + i) % CAPACITY];
        }
        return count;
    }

private:
    struct LockGuard {
        explicit LockGuard(const DiagRing* ring)
            : m_ring(ring)
        {
#ifdef _WIN32
            EnterCriticalSection(&m_ring->m_lock);
#endif
        }

        ~LockGuard() {
#ifdef _WIN32
            LeaveCriticalSection(&m_ring->m_lock);
#endif
        }

        const DiagRing* m_ring;
    };

#ifdef _WIN32
    mutable CRITICAL_SECTION m_lock;
#endif
    DiagEvent m_events[CAPACITY] = {};
    size_t    m_head = 0;
    size_t    m_count = 0;
};

} // namespace madfilter
