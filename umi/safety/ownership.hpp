#pragma once

#include <type_traits>
#include <utility>
#include <algorithm>
#include <umi/concepts/non_void.hpp>

namespace umi {

template<NonVoid T, NonVoid Err>
class [[nodiscard]] Ownership {
public:
    using ValueType = T;
    using ReasonType = Err;
public:
    Ownership(T&& value, Err&& err)
        : value(std::move(value))
        , reason(err)
    {}

    template<typename... Args>
    explicit Ownership(Err&& err, std::in_place_t, Args&&... args)
        : value(std::forward<Args>(args)...)
        , reason(std::move(err))
    {}

    Ownership(const Ownership&) = delete;
    Ownership& operator=(const Ownership&) = delete;

    Ownership(Ownership&& other) noexcept(std::is_nothrow_move_constructible_v<T> && std::is_nothrow_move_constructible_v<Err>)
        : value(std::move(other.value))
        , reason(std::move(other.reason))
    {}

    Ownership& operator=(Ownership&& other) noexcept(std::is_nothrow_move_assignable_v<T> && std::is_nothrow_move_assignable_v<Err>) {
        if (this != &other) {
            value = std::move(other.value);
            reason = std::move(other.reason);
        }
        return *this;
    }

    const Err& Reason() const& {
        return reason;
    }

    Err& Reason() & {
        return reason;
    }

    Err&& Reason() && {
        return std::move(reason);
    }

    const Err&& Reason() const&& {
        return std::move(reason);
    }

    const T& Value() const& {
        return value;
    }

    T& Value() & {
        return value;
    }

    T&& Value() && {
        return std::move(value);
    }

    const T&& Value() const&& {
        return std::move(value);
    }

    template<std::size_t I>
    constexpr decltype(auto) get() && {
        if constexpr (I == 0) {
            return std::move(value);
        } else if constexpr (I == 1) {
            return std::move(reason);
        }
    }

private:
    T value;
    Err reason;
};

namespace ownership {

// Just std::move but with much clear use-case semantics
template<typename T>
[[nodiscard]] constexpr std::remove_reference_t<T>&& Pass(T&& t) {
    return static_cast<std::remove_reference_t<T>&&>(t);
}

// Just std::move but with much clear use-case semantics
template<typename T>
[[nodiscard]] constexpr std::remove_reference_t<T>&& Invade(T&& t) {
    return static_cast<std::remove_reference_t<T>&&>(t);
}

} // namespace ownership

} // namespace umi

namespace std {

template<typename T, typename E>
struct tuple_size<umi::Ownership<T, E>>
    : std::integral_constant<std::size_t, 2> {};

template<typename T, typename E>
struct tuple_element<1, umi::Ownership<T, E>> {
    using type = E;
};

template<typename T, typename E>
struct tuple_element<0, umi::Ownership<T, E>> {
    using type = T;
};

} // namespace std

