#pragma once

#include "umi/sync/internal/wait_slots.hpp"
#include <cstdint>
#include <limits>
#include <tuple>

#include <umi/runtime/scheduler.hpp>
#include <umi/runtime/co_handle.hpp>

#include <umi/sync/chan.hpp>
#include <umi/sync/internal/fast_rand.hpp>

#include <umi/safety/expect.hpp>

namespace umi {

struct [[nodiscard]] SelectionResult {

};

namespace internal {

template<typename T>
concept ChanOp = requires (T op) {
    { op.ChanAddress() } -> std::same_as<std::uintptr_t>;
    { op.LockChanMutex() } -> std::same_as<void>;
    { op.UnlockChanMutex() } -> std::same_as<void>;
    { T::kIsReadOp } -> std::convertible_to<bool>;
};

template<typename T>
struct ReadOp final {
public:
    static constexpr bool kIsReadOp = true;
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

    static_assert(kOpCount != 0, "You implemented deadlock");
    static_assert(kOpCount <= std::numeric_limits<OpIndexType>::max(), "Too many select cases");
public:

    explicit SelectAwaiter(ChanCalls&&... ops)
        : SelectAwaiter(std::make_index_sequence<sizeof...(ChanCalls)>{},
                        std::forward<ChanCalls>(ops)...)
    {}


    bool await_ready() { return false; }

    bool await_suspend(CoHandle caller) noexcept {
        constexpr bool need_parking = true;

        for (OpIndexType i : lock_order) {
            ApplyAt(i, [](auto& op){ op.LockChanMutex(); });
        }

        // RAII - unlocking
        umi::Defer unlock_all{
            [this](){
                for (OpIndexType i : lock_order) {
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


        for (internal::WaitSlot& ws : wait_pool) {
            ws.caller = caller;
            ws.select_winner = &winner;
        }

        // TODO: PARKING
        for (OpIndexType i : poll_order) {
            ApplyAt(i, [this] (auto& op) {

            });
        }
    }

    [[nodiscard]] SelectionResult await_resume() {
        for (OpIndexType i : lock_order) {
            ApplyAt(i, [](auto& op){ op.LockChanMutex(); });
        }

        // RAII - unlocking
        umi::Defer unlock_all{
            [this](){
                for (OpIndexType i : lock_order) {
                    ApplyAt(i, [](auto& op) { op.UnlockChanMutex(); });
                }
            }
        };

        // TODO: channels cleanup
        return {};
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

        auto cmp = [&chan_addresses](std::uint16_t a, std::uint16_t b) {
            return chan_addresses[a] < chan_addresses[b];
        };

        // Construct lock order
        std::make_heap(lock_order.begin(), lock_order.end(), cmp);
        std::sort_heap(lock_order.begin(), lock_order.end(), cmp);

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
    OpIndexType chan_closed = -1;
    std::atomic<ssize_t> winner = -1;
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
inline internal::SelectAwaiter<ChanCalls...> Select(ChanCalls&&... c) {
    static_assert(sizeof...(ChanCalls) > 0, "deadlock occured");
    return internal::SelectAwaiter<std::decay_t<ChanCalls>...>(std::forward<ChanCalls>(c)...);
}

} // namespace umi
