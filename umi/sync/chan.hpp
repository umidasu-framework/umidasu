#pragma once

#include <mutex>
#include <utility>

#include <umi/runtime/co.hpp>
#include <umi/runtime/co_handle.hpp>
#include <umi/runtime/scheduler.hpp>
#include <umi/runtime/internal/mpmc_queue.hpp>

#include <umi/safety/expect.hpp>
#include <umi/safety/ownership.hpp>
#include <umi/safety/defer.hpp>

#include <umi/sync/internal/wait_slots.hpp>
#include <umi/sync/internal/circular_buffer.hpp>

namespace umi {

enum class Mode {
    kRead,
    kWrite,
    kReadWrite
};

enum class ChanError {
    kChannelClosed,
    kChannelFull,
    kChannelEmpty,
    kChannelBlocked,
};

namespace internal {

template<typename T>
class ChanState final {
public:

    explicit ChanState(std::uint32_t capacity)
        : data(capacity)
        , is_closed(false)
    {}

    ChanState(const ChanState&) = delete;
    ChanState& operator=(ChanState&) = delete;

    bool UnsafeFull() const noexcept {
        return data.Full();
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

        while (!internal::Empty(&parked_readers)) {
            WakeUpReader();
        }

        while (!internal::Empty(&parked_writers)) {
            WakeUpWriter();
        }
    }

    Expect<void, Ownership<T, ChanError>> TryWrite(T&& v) {
        if (IsClosed()) {
            return OwnershipWithFailure(ownership::Pass(v), ChanError::kChannelClosed);
        }

        std::unique_lock _(mutex);
        return UnsafeTryWrite(ownership::Pass(v));
    }

    Expect<void, Ownership<T, ChanError>> UnsafeTryWrite(T&& v) {
        if (IsClosed()) {
            return OwnershipWithFailure(ownership::Pass(v), ChanError::kChannelClosed);
        }

        if (auto op = data.TryWrite(ownership::Pass(v)); op.Succeed()) {
            umi::Defer _{[this] {WakeUpReader();}};
            return Ok();
        } else {
            Ownership<T, CircularBufferError> own = ownership::Invade(op).GetFailure();
            return OwnershipWithFailure(ownership::Invade(own).Value(), ChanError::kChannelFull);
        }
    }

    void WakeUpReader() {
        std::cout << "Reader wake-up" << std::endl;
        if (internal::Empty(&parked_readers)) {
            return;
        }

        WaitSlot* curr = parked_readers.sentinel_front;
        while (curr != nullptr) {
            if (curr->select_winner) {
                // is waiting select, we should notify it as winner or ignore
                // it should be already woke up
                ssize_t winner = curr->select_winner->load(std::memory_order::acquire);
                if (winner == -1) {
                    // Winner case
                    curr->select_winner->store(curr->curr_index, std::memory_order::release);
                } else {
                    // Looser case
                    curr = curr->next;
                    continue;
                }
            }
            GetScheduler().Post(curr->caller);
        }
    }

    void WakeUpWriter() {
        std::cout << "Writer wake-up" << std::endl;
        if (internal::Empty(&parked_writers)) {
            return;
        }

        WaitSlot* curr = parked_writers.sentinel_front;
        while (curr != nullptr) {
            if (curr->select_winner) {
                // is waiting select, we should notify it as winner or ignore
                // it should be already woke up
                ssize_t winner = curr->select_winner->load(std::memory_order::acquire);
                if (winner == -1) {
                    // Winner case
                    curr->select_winner->store(curr->curr_index, std::memory_order::release);
                } else {
                    // Looser case
                    curr = curr->next;
                    continue;
                }
            }
            GetScheduler().Post(curr->caller);
        }
    }

    Expect<T, ChanError> TryRead() {
        if (IsClosed()) {
            return Failure(ChanError::kChannelClosed);
        }
        std::unique_lock _(mutex);
        return UnsafeTryRead();
    }

    Expect<T, ChanError> UnsafeTryRead() {
        if (IsClosed()) {
            return Failure(ChanError::kChannelClosed);
        }

        if (auto op = data.Read(); op.Succeed()) {
            umi::Defer _{[this] {WakeUpWriter();}};
            return ownership::Invade(op).PropagateValue();
        }

        return Failure(ChanError::kChannelEmpty);
    }

    struct ParkingAwaiter {
    public:
        bool await_ready() {
            return false;
        }

        // TODO: discover lock-free improvements
        bool await_suspend(CoHandle caller) noexcept {
            constexpr bool need_parking = true;
            if (parent->is_closed.load(std::memory_order::acquire)) {
                return !need_parking;
            }

            std::unique_lock _(parent->mutex);

            if (parent->is_closed.load(std::memory_order::acquire)) {
                return !need_parking;
            }

            waiter.caller = caller;
            waiter.select_winner = nullptr;

            if (!reader) {
                internal::PushBack(&(parent->parked_writers), &waiter);
            } else {
                internal::PushBack(&(parent->parked_readers), &waiter);
            }

            return need_parking;
        }

        Expect<void, ChanError> await_resume() {
            std::unique_lock _(parent->mutex);
            WaitQueue* src = reader? &parent->parked_readers : &parent->parked_writers;
            internal::Unlink(src, &waiter);

            if (parent->is_closed.load(std::memory_order::acquire)) {
                return Failure(ChanError::kChannelClosed);
            }
            return Ok();
        }

    public:
        ChanState<T>* parent;
        internal::WaitSlot waiter;
        bool reader;
    };

    [[nodiscard]] ParkingAwaiter ParkWriter() {
        std::cout << "Return park_awaiter(Writer)" << std::endl;
        return ParkingAwaiter{.parent = this, .reader=false};
    }

    [[nodiscard]] ParkingAwaiter ParkReader() {
        std::cout << "Return park_awaiter(Reader)" << std::endl;
        return ParkingAwaiter{.parent = this, .reader=true};
    }

    void Lock() {
        mutex.lock();
    }

    void Unlock() {
        mutex.unlock();
    }

public:
    std::mutex mutex;
    internal::CBStorage<T> data;
    internal::WaitQueue parked_readers;
    internal::WaitQueue parked_writers;
    std::atomic<bool> is_closed;
};

template<typename T>
using ChanStatePtr = std::shared_ptr<ChanState<T>>;

template<typename T, typename... Args>
inline ChanStatePtr<T> AllocateChanState(Args&&... args) {
    return std::make_shared<ChanState<T>>(std::forward<Args>(args)...);
}

} // namespace internal

template<NonVoid T, Mode mode = Mode::kReadWrite>
class Chan;

template<NonVoid T>
class Chan<T, Mode::kRead> final {
public:
    using ChanStatePtr = internal::ChanStatePtr<T>;
public:

    Chan(Chan<T, Mode::kReadWrite> other)
        : state_ptr(other.GetLowestLayer())
    {}

    Chan(const Chan<T, Mode::kRead>& other)
        : state_ptr(other.GetLowestLayer())
    {}

    CoExpect<T, ChanError> Read() {
        while (true) {
            auto res = state_ptr->TryRead();
            if (res.Succeed()) {
                co_return Ok(ownership::Invade(res).Value());
            }

            if (res.GetFailure() == ChanError::kChannelClosed) {
                co_return Failure(res.GetFailure());
            }

            auto await_status = co_await state_ptr->ParkReader();
            if (await_status.Failed() && await_status.GetFailure() == ChanError::kChannelClosed) {
                co_return Failure(await_status.GetFailure());
            }
        }
    }

    void Close() {
        state_ptr->CloseAndWakeUpAll();
    }

    [[nodiscard]] ChanStatePtr GetLowestLayer() const {
        return state_ptr;
    }

private:
    mutable ChanStatePtr state_ptr;
};

template<NonVoid T>
class Chan<T, Mode::kWrite> final {
public:
    using ChanStatePtr = internal::ChanStatePtr<T>;
public:

    Chan(Chan<T, Mode::kReadWrite> other)
        : state_ptr(other.GetLowestLayer())
    {}

    Chan(const Chan<T, Mode::kWrite>& other)
        : state_ptr(other.GetLowestLayer())
    {}

    CoExpect<void, Ownership<T, ChanError>> Write(T&& result) {

        while (true) {
            auto res = state_ptr->TryWrite(ownership::Pass(result));
            if (res.Succeed()) {
                co_return Ok();
            }

            auto own = umi::ownership::Invade(res).Recover();
            result = umi::ownership::Invade(own).Value();

            if (own.Reason() == ChanError::kChannelClosed) {
                co_return OwnershipWithFailure(ownership::Pass(result), ownership::Invade(own).Reason());
            }

            auto sleep_res = co_await state_ptr->ParkWriter();
            if (sleep_res.Failed() && sleep_res.GetFailure() == ChanError::kChannelClosed) {
                co_return OwnershipWithFailure(ownership::Pass(result), ChanError::kChannelClosed);
            }
        }

        co_return Ok();
    }

    template<typename... Args>
    CoExpect<void, Ownership<T, ChanError>> Write(std::in_place_t, Args&&... args) {
        T element{std::forward<Args>(args)...};
        co_return Write(ownership::Pass(element));
    }

    void Close() {
        state_ptr->CloseAndWakeUpAll();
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
class Chan<T, Mode::kReadWrite> final {
public:
    using ChanStatePtr = internal::ChanStatePtr<T>;
public:

    explicit Chan(BufferedType, std::size_t capacity)
        : state_ptr(std::make_shared<internal::ChanState<T>>(capacity))
    {
        // TODO: buffered way
    }

    explicit Chan(UnbufferedType)
    {
        throw std::runtime_error("Is not implemented");
        // TODO: unbuffered way
    }

    CoExpect<void, Ownership<T, ChanError>> Write(T&& result) {

        while (true) {
            auto res = state_ptr->TryWrite(ownership::Pass(result));
            if (res.Succeed()) {
                co_return Ok();
            }

            auto own = umi::ownership::Invade(res).Recover();
            result = umi::ownership::Invade(own).Value();

            if (own.Reason() == ChanError::kChannelClosed) {
                co_return OwnershipWithFailure(ownership::Pass(result), ownership::Invade(own).Reason());
            }

            auto sleep_res = co_await state_ptr->ParkWriter();
            if (sleep_res.Failed() && sleep_res.GetFailure() == ChanError::kChannelClosed) {
                co_return OwnershipWithFailure(ownership::Pass(result), ChanError::kChannelClosed);
            }
        }

        co_return Ok();
    }

    template<typename... Args>
    CoExpect<void, Ownership<T, ChanError>> Write(std::in_place_t, Args&&... args) {
        T element{std::forward<Args>(args)...};
        co_return Write(ownership::Pass(element));
    }

    CoExpect<T, ChanError> Read() {
        while (true) {
            auto res = state_ptr->TryRead();
            if (res.Succeed()) {
                co_return Ok(ownership::Invade(res).Value());
            }

            if (res.GetFailure() == ChanError::kChannelClosed) {
                co_return Failure(res.GetFailure());
            }

            auto await_status = co_await state_ptr->ParkReader();
            if (await_status.Failed() && await_status.GetFailure() == ChanError::kChannelClosed) {
                co_return Failure(await_status.GetFailure());
            }
        }
    }

    [[nodiscard]] ChanStatePtr GetLowestLayer() const {
        return state_ptr;
    }

    void Close() {
        state_ptr->CloseAndWakeUpAll();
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
