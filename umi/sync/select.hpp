#pragma once

#include <cstdint>
#include <limits>
#include <tuple>

#include <umi/runtime/scheduler.hpp>
#include <umi/runtime/co_handle.hpp>

#include <umi/sync/chan.hpp>
#include <umi/sync/internal/fast_rand.hpp>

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

    WriteOp&& OrRecoverTo(T& recover_ref) {
        recover_dst = &recover_ref;
        return *this;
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

    static_assert(kOpCount != 0, "You implemented deadlock");
    static_assert(kOpCount <= std::numeric_limits<OpIndexType>::max(), "Too many select cases");
public:

    explicit SelectAwaiter(ChanCalls&&... ops)
        : SelectAwaiter(std::make_index_sequence<sizeof...(ChanCalls)>{},
                        std::forward<ChanCalls>(ops)...)
    {}


    bool await_ready() { return false; }

    void await_suspend(CoHandle caller) noexcept {
        for (OpIndexType i : lock_order) {
            ApplyAt(i, [](auto& op){ op.LockChanMutex(); });
        }


        for (OpIndexType i : poll_order) {
            ApplyAt(i, [](auto& op){ return op.Try(); });
        }

        for (OpIndexType i : lock_order) {
            ApplyAt(i, [](auto& op) { op.UnlockChanMutex(); });
        }
    }

    SelectionResult await_resume() {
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
    R Dispatch(std::size_t idx, Fn&& fn, std::index_sequence<Is...>) {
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
    return internal::WriteOp<std::decay_t<T>>{wchan.GetLowestLayer()};
}

template<internal::ChanOp... ChanCalls>
inline internal::SelectAwaiter<ChanCalls...> Select(ChanCalls&&... c) {
    static_assert(sizeof...(ChanCalls) > 0, "deadlock occured");
    return internal::SelectAwaiter<std::decay_t<ChanCalls>...>(std::forward<ChanCalls>(c)...);
}

} // namespace umi
