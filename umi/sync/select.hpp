#pragma once

#include "umi/sync/internal/wait_slots.hpp"
#include <atomic>
#include <cstdint>
#include <limits>
#include <tuple>

#include <umi/runtime/scheduler.hpp>
#include <umi/runtime/co_handle.hpp>

#include <umi/sync/chan.hpp>
#include <umi/sync/internal/fast_rand.hpp>

#include <umi/safety/expect.hpp>

namespace umi {

struct [[nodiscard("missed selection result")]] SelectionResult {
public:

    explicit SelectionResult(ssize_t winner)
        : winner_index(winner)
    {}

    operator std::size_t() {
        return winner_index;
    }

    bool OpDone() {
        return true;
    }


private:
    ssize_t winner_index;

};

namespace internal {

template<typename T>
concept ChanOp = requires (T op) {
    { op.ChanAddress() } -> std::same_as<std::uintptr_t>;
    { op.LockChanMutex() } -> std::same_as<void>;
    { op.UnlockChanMutex() } -> std::same_as<void>;
    { op.IsReadOp() } -> std::same_as<bool>;
};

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

    Expect<void, ChanError> Try() {
        Expect<T, ChanError> val = chan->TryRead();
        if (val.Failed()) {
            return ownership::Invade(val).PropagateFailure();
        }

        T* construct_location = nullptr;
        if (read_local) {
            construct_location = local;
        } else {
            construct_location = remote;
        }

        std::construct_at(construct_location, ownership::Pass(val).Value());
        return Ok();
    }

    bool IsReadOp() const noexcept {
        return true;
    }
public:
    ChanStatePtr<T> chan;
    union {
        alignas(T) std::byte local[sizeof(T)]; // readed value should be returned as selected
        T* remote;                             // otherwise it should be written to provided address
    };

    [[no_unique_address]] bool read_local;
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
    // WriteOp&& OrRecoverTo(T& recover_ref) && {
    //     recover_dst = &recover_ref;
    //     return *this;
    // }

    Expect<void, ChanError> Try() {
        Expect<void, Ownership<T, ChanError>> res = chan->TryWrite(ownership::Pass(data));

        if (res.Failed()) {
            return RecoverAndPropagateReason(res, data);
        }

        return Ok();
    }

    bool IsReadOp() const noexcept {
        return false;
    }

public:
    ChanStatePtr<T> chan;
    T data;
    T* recover_dst;
};


template<ChanOp... ChanCalls>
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
                if (chan_closed != kNotClosed || selected) {
                    return;
                }
                Expect<void, ChanError> err = op.Try();
                if (err.Succeed()) {
                    selected = true;
                    return;
                }

                if (err.GetFailure() == ChanError::kChannelClosed) {
                    chan_closed = i;
                }
            });
        }

        if (chan_closed != kNotClosed) {
            return !need_parking;
        }


        for (ssize_t i = 0; i < wait_pool.size(); i++) {
            wait_pool[i].caller = caller;
            wait_pool[i].select_winner = &winner;
            wait_pool[i].curr_index = i;
        }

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

    [[nodiscard]] SelectionResult await_resume() {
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

//         umi::SelectionResult winner;
//         ApplyAt(winner.load(std::memory_order::acquire), [this] (auto& op) {
//             Expect<void, ChanError> res = op.Try();
//             if (res.Succeed()) {
//                 return;
//             }
//             if (res.GetFailure() == ChanError::kChannelClosed) {
//                 return;
//             } else {
//                 /// ???? what to do there ????
//             }
//         });
//         return {};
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
        last_index_to_lock = it.base() - lock_order.begin();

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
};

} // namespace internal

template<typename T>
inline internal::WriteOp<std::decay_t<T>> CaseWrite(WChan<T> wchan, T&& data) {
    return internal::WriteOp<std::decay_t<T>>{wchan.GetLowestLayer(), std::forward<T>(data) };
}

template<typename T>
inline internal::WriteOp<std::decay_t<T>> CaseWrite(RWChan<T> wchan, T&& data) {
    return internal::WriteOp<std::decay_t<T>>{wchan.GetLowestLayer(), std::forward<T>(data) };
}

template<typename T>
inline internal::ReadOp<std::decay_t<T>> CaseRead(RChan<T> rchan) {
    return internal::ReadOp<T>{};
}

template<typename T>
inline internal::ReadOp<std::decay_t<T>> CaseRead(RWChan<T> wchan) {
    return internal::ReadOp<std::decay_t<T>>{wchan.GetLowestLayer()};
}

template<internal::ChanOp... ChanCalls>
inline Co<SelectionResult> Select(ChanCalls&&... c) {
    static_assert(sizeof...(ChanCalls) > 0, "You implemented deadlock, please consider another options");
    internal::SelectAwaiter<std::decay_t<ChanCalls>...> selection_awaiter(std::forward<ChanCalls>(c)...);


    while(true) {
        SelctionResult res = co_await selection_awaiter;
        co_return res;
    }
}

} // namespace umi
