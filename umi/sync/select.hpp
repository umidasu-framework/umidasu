#pragma once

#include <coroutine>
#include <cstddef>
#include <memory>
#include <atomic>
#include <cstdint>
#include <limits>
#include <tuple>
#include <functional>

#include <umi/runtime/scheduler.hpp>
#include <umi/runtime/co_handle.hpp>

#include <umi/safety/expect.hpp>

#include <umi/sync/chan.hpp>
#include <umi/sync/internal/fast_rand.hpp>
#include <umi/sync/internal/wait_slots.hpp>

namespace umi {

class CaseBody;

namespace internal {

template<typename T>
concept ChanOp = requires (T op) {
    { op.ChanAddress() } -> std::same_as<std::uintptr_t>;
    { op.LockChanMutex() } -> std::same_as<void>;
    { op.UnlockChanMutex() } -> std::same_as<void>;
    { op.IsReadOp() } -> std::same_as<bool>;
};

template<std::size_t kInlineBufferSize, ChanOp... ChanCalls>
class SelectAwaiter;

} // namespace internal

template<internal::ChanOp... ChanCalls>
inline Co<void> Select(ChanCalls&&... c);

struct [[nodiscard("Definitely an abuse, SelectionResult should not be used as standalone value")]]
SelectionResult final {
public:

    template<std::size_t kInlineBufferSize, internal::ChanOp... ChanCalls>
    friend class internal::SelectAwaiter;

    template<internal::ChanOp... ChanCalls>
    friend Co<void> Select(ChanCalls&&... c);
public:

    SelectionResult()
        : buffer_ptr(nullptr)
        , readed_value_ptr(nullptr)
        , buffer_capacity(0)
        , winner_idx(-1)
        , repeat_select(false)
        , winner_closed(false)
    {}

    SelectionResult(const SelectionResult&) = delete;
    SelectionResult& operator=(const SelectionResult&) = delete;

    SelectionResult(SelectionResult&& other) noexcept
        : buffer_ptr(std::exchange(other.buffer_ptr, nullptr))
        , readed_value_ptr(std::exchange(other.readed_value_ptr, nullptr))
        , buffer_capacity(std::exchange(other.buffer_capacity, 0))
        , winner_idx(std::exchange(other.winner_idx, -1))
        , repeat_select(std::exchange(other.repeat_select, false))
        , winner_closed(std::exchange(other.winner_closed, false))
    {}

    SelectionResult& operator=(SelectionResult&& other) noexcept {
        if (&other != this) {
            buffer_ptr = std::exchange(other.buffer_ptr, nullptr);
            readed_value_ptr = std::exchange(other.readed_value_ptr, nullptr);
            buffer_capacity = std::exchange(other.buffer_capacity, 0);
            winner_idx = std::exchange(other.winner_idx, -1);
            repeat_select = std::exchange(other.repeat_select, false);
            winner_closed = std::exchange(other.winner_closed, false);
        }
        return *this;
    }

    ~SelectionResult() {}


    friend class CaseBody;

    bool ChanClosed() const {
        return false;
    }

    template<typename T>
    T& As() & {
        return *reinterpret_cast<T*>(readed_value_ptr);
    }

    template<typename T>
    T&& As() && {
        return ownership::Pass(*reinterpret_cast<T*>(readed_value_ptr));
    }

private:

    struct AllocationHeader {
        std::size_t size;
        bool on_heap;
    };


    bool SpuriousWakeUp() const {
        return repeat_select;
    }

private:
    std::byte* buffer_ptr = nullptr; // Pointer to umi::SelectAwaiter stack-storage
                                     // Used indirectly in CaseBody::new

    void* readed_value_ptr = nullptr; // Basically is safe to store such pointer
                                      // because umi::Select must not be done until
                                      // user callback is finished
    std::size_t buffer_capacity = 0;
    std::size_t winner_idx = 0;

    bool repeat_select = false;
    bool winner_closed = false;
};

class CaseBody final {
public:

    struct promise_type;

public:
    std::coroutine_handle<promise_type>  handle;
};

struct CaseBody::promise_type {
    std::coroutine_handle<> continuation;

    CaseBody get_return_object() {
        return {std::coroutine_handle<promise_type>::from_promise(*this)};
    }

    std::suspend_always initial_suspend() noexcept {
        return {};
    }

    std::suspend_never final_suspend() noexcept { return {}; }


    // TODO: CHECK
    static void* operator new(std::size_t size, SelectionResult& ctx) noexcept {
        const std::size_t total_required = size + sizeof(SelectionResult::AllocationHeader);

        void* ptr = ctx.buffer_ptr;
        std::size_t space = ctx.buffer_capacity;

        if (ptr && std::align(alignof(SelectionResult::AllocationHeader),
                              sizeof(SelectionResult::AllocationHeader), ptr, space)) {

            if (space >= total_required) {
                auto* header = new (ptr) SelectionResult::AllocationHeader{size, false};
                return static_cast<std::byte*>(ptr) + sizeof(SelectionResult::AllocationHeader);
            }
        }

        void* raw = ::operator new(total_required);
        auto* header = new (raw) SelectionResult::AllocationHeader{size, true};

        return static_cast<std::byte*>(raw) + sizeof(SelectionResult::AllocationHeader);
    }

    // TODO: CHECK
    static void operator delete(void* ptr, std::size_t size) {
        auto* header = reinterpret_cast<SelectionResult::AllocationHeader*>(
            static_cast<std::byte*>(ptr) - sizeof(SelectionResult::AllocationHeader)
        );

        if (header->on_heap) {
            ::operator delete(header);
        } else {
            header->~AllocationHeader();
        }
    }

    void unhandled_exception() { std::terminate(); }

    void return_void() {}
};

namespace internal {

using CaseBodyCoro = std::function<CaseBody(SelectionResult&)>;

template<typename T>
struct ReadOp final {
public:

    inline std::uintptr_t ChanAddress() const noexcept {
        return reinterpret_cast<std::uintptr_t>(chan.get());
    }

    inline void LockChanMutex() {
        chan->Lock();
    }

    inline void UnlockChanMutex() {
        chan->Unlock();
    }

    Expect<void, ChanError> UnsafeTry() {
        Expect<T, ChanError> val = chan->UnsafeTryRead();
        if (val.Failed()) {
            return ownership::Invade(val).PropagateFailure();
        }
        readed = true;
        std::construct_at(readed_value, ownership::Pass(val).Value());
        return Ok();
    }

    consteval bool IsReadOp() const noexcept {
        return true;
    }

    CaseBody operator()(SelectionResult& res) {
        return  callback(res);
    }

    void Recover() {}

public:
    ChanStatePtr<T> chan;
    alignas(T) std::byte readed_value[sizeof(T)];
    CaseBodyCoro callback;
    bool readed = false;
};


template<typename T>
struct WriteOp final {
public:
    static constexpr bool kIsReadOp = false;
public:
    std::uintptr_t ChanAddress() const noexcept {
        return reinterpret_cast<std::uintptr_t>(chan.get());
    }

    inline void LockChanMutex() {
        chan->Lock();
    }

    inline void UnlockChanMutex() {
        chan->Unlock();
    }

    // Should be used only while initiating Selection
    WriteOp&& OrRecoverValueTo(T* recover_ref) && {
        recover_dst = recover_ref;
        return ownership::Pass(*this);
    }

    Expect<void, ChanError> UnsafeTry() {
        Expect<void, Ownership<T, ChanError>> res = chan->UnsafeTryWrite(ownership::Pass(data));

        if (res.Failed()) {
            return RecoverAndPropagateReason(res, data);
        }

        return Ok();
    }

    consteval bool IsReadOp() const noexcept {
        return false;
    }

    void Recover() {
        if (!recover_dst) {
            return;
        }

        std::destroy_at(recover_dst);
        std::construct_at(recover_dst, ownership::Pass(data));
    }

    CaseBody operator()(SelectionResult& res) {
        return  callback(res);
    }

public:
    ChanStatePtr<T> chan;
    T data;
    T* recover_dst = nullptr;
    CaseBodyCoro callback;
};


template<std::size_t kInlineBufferSize = 512, ChanOp... ChanCalls>
class SelectAwaiter final {
public:
    using OpIndexType = std::uint16_t;
    static constexpr std::size_t kOpCount = sizeof...(ChanCalls);
    static constexpr OpIndexType kNotClosed = -1;

    static_assert(kOpCount != 0, "You implemented deadlock, please consider another options");
    static_assert(kOpCount <= std::numeric_limits<OpIndexType>::max(), "Too many select cases");
public:

    explicit SelectAwaiter(ChanCalls&&... ops)
        : SelectAwaiter(std::make_index_sequence<sizeof...(ChanCalls)>{},
                        std::forward<ChanCalls>(ops)...)
    {}

    // Must be false because we need to call await_suspend, just a stub
    bool await_ready() { return false; }

    bool await_suspend(CoHandle caller) noexcept {
        constexpr bool need_parking = true;

        // Traverse through all unique chans using lock order and lock their mutexes
        for (OpIndexType i = 0; i < last_index_to_lock; i++) {
            ApplyAt(i, [](auto& op){ op.LockChanMutex(); });
        }

        // RAII - unlocking mutexes of all unique channels provided in select
        umi::Defer unlock_all{
            [this](){
                for (OpIndexType i = last_index_to_lock; i != -1; i--) {
                    ApplyAt(i, [](auto& op) { op.UnlockChanMutex(); });
                }
            }
        };


        for (OpIndexType i : poll_order) {
            ApplyAt(i, [this, i] (auto& op) mutable {
                // Skip processing if channel is closed
                if (chan_closed != kNotClosed || selected) {
                    return;
                }

                // Operation called unsafe because it doesn't lock mutex internally
                // We are using unsafe version because we already locked it
                Expect<void, ChanError> err = op.UnsafeTry();
                if (err.Succeed()) {
                    selected = true;
                    return;
                }

                // If the channel is closed we shell refuse futher processing
                if (err.GetFailure() == ChanError::kChannelClosed) {
                    chan_closed = i;
                }
            });
        }

        // If we found closed channel we can't park in every channel
        // return !need_parking to cause immidiate resume of caller coroutine
        if (chan_closed != kNotClosed) {
            return !need_parking;
        }


        // Initialize wait_pool, it will be used for parking in channels
        for (ssize_t i = 0; i < wait_pool.size(); i++) {
            wait_pool[i].caller = caller;
            wait_pool[i].select_winner = &winner;
            wait_pool[i].curr_index = i;
        }

        // Parking on channels
        for (OpIndexType i : poll_order) {
            ApplyAt(i, [this, i] (auto& op) {
                WaitQueue* park_to = nullptr;
                if (op.IsReadOp()) {
                    park_to = &op.chan->parked_readers;
                } else {
                    park_to = &op.chan->parked_writers;
                }

                internal::PushBack(park_to, &wait_pool[i]);
            });
        }

        return need_parking;
    }

    SelectionResult await_resume() {
        for (OpIndexType i = 0; i < last_index_to_lock; i++) {
            ApplyAt(i, [](auto& op){ op.LockChanMutex(); });
        }

        // RAII - unlocking
        umi::Defer unlock_all{
            [this](){
                for (OpIndexType i = last_index_to_lock; i != -1; i--) {
                    ApplyAt(i, [](auto& op) { op.UnlockChanMutex(); });
                }
            }
        };

        SelectionResult result;
        result.buffer_ptr = buffer;
        result.buffer_capacity = kInlineBufferSize;

        std::size_t winner_idx = winner.load(std::memory_order::seq_cst);

        ApplyAt(winner_idx, [&result] (auto& op) {
            Expect<void, ChanError> status = op.UnsafeTry();
            if (status.Succeed()) {
                if (op.IsReadOp()) {
                    result.readed_value_ptr = reinterpret_cast<void*>(op.readed_value);
                }
                return;
            }

            op.Recover();

            ChanError ce = status.GetFailure();
            if (ce == ChanError::kChannelClosed) {
                result.winner_closed = true;
                return;
            }

            result.repeat_select = true;
        });


        // Recover user data when it's necessery
        for (OpIndexType i : poll_order) {
            if (i == winner) {
                continue;
            }

            ApplyAt(i, [](auto& op) {
                op.Recover();
            });
        }

        return result;
    }

private:

    template<std::size_t... Is>
    SelectAwaiter(std::index_sequence<Is...>, ChanCalls&&... ops)
        : cases(std::forward<ChanCalls>(ops)...)
        , lock_order{ static_cast<OpIndexType>(Is)... }
        , poll_order{ static_cast<OpIndexType>(Is)... }
    {
        // Ugly
        // Constructs array of chan addresses, they are
        // needed for constructing lock order
        auto chan_addresses = std::apply([](auto const&... ops) {
            return std::array<std::uintptr_t, sizeof...(ChanCalls)>{
                ops.ChanAddress()...
            };
        }, cases);

        auto address_less = [&chan_addresses](std::uint16_t a, std::uint16_t b) {
            return chan_addresses[a] < chan_addresses[b];
        };

        auto address_eq = [&chan_addresses](std::uint16_t a, std::uint16_t b) {
            return chan_addresses[a] == chan_addresses[b];
        };

        // Construct lock order
        // To prevent potential deadlocks all threads that operates on multiple
        // channels using umi::Select must have the same lock-order.
        std::make_heap(lock_order.begin(), lock_order.end(), address_less);
        std::sort_heap(lock_order.begin(), lock_order.end(), address_less);

        // Prevent deadlock by locking only unique adresses:
        // User may use RWChan for reading and writing in the same `Select` statement,
        // so same address may be used twice, it is dangerous because in ChanState operates
        // with non-recursive mutexes. Repeated lock will cause deadlock
        auto it = std::unique(lock_order.begin(), lock_order.end(), address_eq);
        last_index_to_lock = std::distance(lock_order.begin(), it);

        // Construct poll order
        internal::FastRand rand_gen;
        std::shuffle(poll_order.begin(), poll_order.end(), rand_gen);
    }

    template<typename R = void, typename Fn>
    [[nodiscard]] R ApplyAt(std::size_t idx, Fn&& fn) {
        return Dispatch<R>(idx, std::forward<Fn>(fn), std::make_index_sequence<kOpCount>{});
    }

    // Ugly asf
    // Constructs jump table to dispatch tuple indexes in runtime
    template<typename R, typename Fn, std::size_t... Is>
    [[nodiscard]] R Dispatch(std::size_t idx, Fn&& fn, std::index_sequence<Is...>) {
        using Trampoline = R (*)(SelectAwaiter*, Fn&&);
        static constexpr Trampoline table[] = {
            [](SelectAwaiter* self, Fn&& f) -> R {
                if constexpr (std::is_void_v<R>) {
                    f(std::get<Is>(self->cases));
                } else {
                    return static_cast<R>(f(std::get<Is>(self->cases)));
                }
            }...
        };
        return table[idx](this, std::forward<Fn>(fn));
    }

private:
    std::tuple<ChanCalls...> cases;
    std::array<OpIndexType, kOpCount> lock_order;
    std::array<OpIndexType, kOpCount> poll_order;
    std::array<internal::WaitSlot, kOpCount> wait_pool;
    std::atomic<ssize_t> winner = -1;
    OpIndexType last_index_to_lock = -1;
    OpIndexType chan_closed = -1;
    bool selected = false;
    alignas(std::max_align_t) std::byte buffer[kInlineBufferSize];
};

} // namespace internal

template<typename T, typename Fn>
inline internal::WriteOp<std::decay_t<T>> CaseWrite(WChan<T> wchan, T&& data, Fn&& fn) {
    return internal::WriteOp<std::decay_t<T>>{wchan.GetLowestLayer(), std::forward<T>(data) };
}

template<typename T, typename Fn>
inline internal::WriteOp<std::decay_t<T>> CaseWrite(RWChan<T> wchan, T&& data, Fn&& fn) {
    return internal::WriteOp<std::decay_t<T>>{wchan.GetLowestLayer(), std::forward<T>(data) };
}

template<typename T, typename Fn>
inline internal::ReadOp<std::decay_t<T>> CaseRead(RChan<T> rchan, Fn&& fn) {
    return internal::ReadOp<T>{rchan.GetLowestLayer()};
}

template<typename T, typename Fn>
inline internal::ReadOp<std::decay_t<T>> CaseRead(RWChan<T> chan, Fn&& fn) {
    return internal::ReadOp<std::decay_t<T>>{chan.GetLowestLayer()};
}

template<internal::ChanOp... ChanCalls>
inline Co<void> Select(ChanCalls&&... c) {
    static_assert(sizeof...(ChanCalls) > 0, "You implemented deadlock, please consider another options");
    internal::SelectAwaiter<512, std::decay_t<ChanCalls>...> selection_awaiter(std::forward<ChanCalls>(c)...);

    bool spurious_wakeup = false;
    while (true) {
        SelectionResult res = co_await selection_awaiter;
        spurious_wakeup = res.SpuriousWakeUp();
        if (spurious_wakeup) {
            continue;
        }

        // TODO: co_await user routine
    };


    co_return;
}

} // namespace umi
