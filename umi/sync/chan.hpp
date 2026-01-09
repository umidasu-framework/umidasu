#pragma once

#include <mutex>
#include <queue>
#include <utility>

#include <umi/runtime/co.hpp>
#include <umi/runtime/co_handle.hpp>
#include <umi/runtime/scheduler.hpp>
#include <umi/sync/internal/circular_buffer.hpp>

namespace umi {

enum class Mode {
    kRead,
    kWrite,
    kReadWrite
};

namespace internal {

template<typename T>
class ChanState {
public:

    explicit ChanState(std::uint32_t capacity)
        : capacity(capacity ? capacity : 1)
        , is_closed(false)
    {}

    ChanState(const ChanState&) = delete;
    ChanState& operator=(ChanState&) = delete;

    bool UnsafeFull() const noexcept {
        return capacity <= data.size();
    }

    bool UnsafeEmpty() const noexcept {
        return data.size() == 0;
    }

    bool IsClosed() const noexcept {
        return is_closed.load(std::memory_order::acquire);
    }

    void CloseAndWakeUpAll() {
        std::unique_lock _(mutex);
        is_closed.store(true, std::memory_order::release);
        umi::Scheduler& sched = umi::GetScheduler();
        while (!parked_readers.empty()) {
            CoHandle top = parked_readers.front();
            parked_readers.pop();
            sched.Post(top);
        }
        while (!parked_writers.empty()) {
            CoHandle top = parked_writers.front();
            parked_writers.pop();
            sched.Post(top);
        }
    }

public:
    std::mutex mutex;
    // TODO: Circular buffer
    std::queue<T> data;
    std::queue<CoHandle> parked_readers;
    std::queue<CoHandle> parked_writers;
    std::uint32_t capacity;
    std::atomic<bool> is_closed;
};

template<typename T>
using ChanStatePtr = std::shared_ptr<ChanState<T>>;

template<typename T>
struct WriterAwaiter {
public:

    explicit WriterAwaiter(ChanStatePtr<T> ptr)
        : state_ptr(ptr)
    {}

    bool await_ready() const noexcept {
        return false;
    }

    bool await_suspend(umi::CoHandle caller) {
        std::unique_lock _(state_ptr->mutex);
        bool need_parking = !state_ptr->IsClosed() && state_ptr->UnsafeFull();
        if (need_parking) {
            state_ptr->parked_writers.emplace(caller);
        }
        return need_parking;
    }

    void await_resume() {}

private:
    ChanStatePtr<T> state_ptr;
};


template<typename T>
struct ReadAwaiter {
public:

    explicit ReadAwaiter(ChanStatePtr<T> ptr)
        : state_ptr(ptr)
    {}

    bool await_ready() const noexcept {
        return false;
    }

    bool await_suspend(umi::CoHandle caller) {
        std::unique_lock _(state_ptr->mutex);
        bool need_parking = !state_ptr->IsClosed() && state_ptr->UnsafeEmpty();
        if (need_parking) {
            state_ptr->parked_readers.emplace(caller);
        }
        return need_parking;
    }

    void await_resume() {}

private:
    ChanStatePtr<T> state_ptr;
};

} // namespace internal

template<typename T, Mode mode = Mode::kReadWrite>
class Chan;

enum class ChanError {
    kChannelClosed,
    kChannelFull,
    kChannelEmpty,
    kChannelBlocked,
};

template<typename T>
class Chan<T, Mode::kRead> {
public:
    using ChanStatePtr = internal::ChanStatePtr<T>;
public:

    Chan(Chan<T, Mode::kWrite> other)
        : state_ptr(other.GetLowestLayer())
    {}

    Chan(Chan<T, Mode::kReadWrite> other)
        : state_ptr(other.GetLowestLayer())
    {}

    Chan(const Chan<T, Mode::kRead>& other)
        : state_ptr(other.GetLowestLayer())
    {}

    CoExpect<T, ChanError> TryRead() {}

    CoExpect<T, ChanError> Read() {}

    void Close() {
        state_ptr->CloseAndWakeUpAll();
    }

    [[nodiscard]] ChanStatePtr GetLowestLayer() const {
        return state_ptr;
    }

private:
    mutable ChanStatePtr state_ptr;
};

template<typename T>
class Chan<T, Mode::kWrite> {
public:
    using ChanStatePtr = internal::ChanStatePtr<T>;
public:

    Chan(Chan<T, Mode::kReadWrite> other)
        : state_ptr(other.GetLowestLayer())
    {}

    Chan(const Chan<T, Mode::kWrite>& other)
        : state_ptr(other.GetLowestLayer())
    {}

    CoExpect<void, ChanError> TryWrite(T&& result) {
        co_return Ok();
    }

    template<typename... Args>
    CoExpect<void, ChanError> TryWrite(std::in_place_t, Args&&... args) {
        co_return Ok();
    }

    CoExpect<void, ChanError> Write(T&& result) {
        co_return Ok();
    }

    template<typename... Args>
    CoExpect<void, ChanError> Write(std::in_place_t, Args&&... args) {
        co_return Ok();
    }

    [[nodiscard]] ChanStatePtr GetLowestLayer() const {
        return state_ptr;
    }

private:
    mutable ChanStatePtr state_ptr;
};

inline constexpr struct BufferedType {} Buffered;
inline constexpr struct UnbufferedType {} Unbuffered;

template<typename T>
class Chan<T, Mode::kReadWrite> {
public:
    using ChanStatePtr = internal::ChanStatePtr<T>;
public:

    explicit Chan(BufferedType, std::size_t size)
    {
        // TODO: buffered way
    }

    explicit Chan(UnbufferedType)
    {
        // TODO: unbuffered way
    }

    CoExpect<void, ChanError> TryWrite(T&& result) {
        co_return Ok();
    }

    template<typename... Args>
    CoExpect<void, ChanError> TryWrite(std::in_place_t, Args&&... args) {
        co_return Ok();
    }

    CoExpect<void, ChanError> Write(T&& result) {
        co_return Ok();
    }

    template<typename... Args>
    CoExpect<void, ChanError> Write(std::in_place_t, Args&&... args) {
        co_return Ok();
    }

    CoExpect<T, ChanError> TryRead() {}

    CoExpect<T, ChanError> Read() {}

    // TODO: finish
    [[nodiscard]] ChanStatePtr GetLowestLayer() const {
        return state_ptr;
    }
private:
    mutable ChanStatePtr state_ptr;
};

template<typename T>
using RChan = Chan<T, Mode::kRead>;

template<typename T>
using WChan = Chan<T, Mode::kWrite>;

template<typename T>
using RWChan = Chan<T, Mode::kReadWrite>;

} // namespace umi
