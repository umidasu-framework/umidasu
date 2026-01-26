#pragma once

#include <type_traits>
#include <umi/concepts/non_void.hpp>
#include <umi/safety/expect.hpp>

namespace umi::internal {

enum class CircularBufferError {
    kBufferFull,
    kBufferEmpty,
};

template<NonVoid T>
class CBStorage {
public:

    explicit CBStorage(std::size_t cap)
        : buffer_ptr(new std::byte[cap * sizeof(T)])
        , rd(0)
        , wt(0)
        , size(0)
        , capacity(cap)
    {}

    CBStorage(const CBStorage&) = delete;
    CBStorage& operator=(const CBStorage&) = delete;
    CBStorage(CBStorage&&) = delete;
    CBStorage& operator=(CBStorage&&) = delete;

    [[nodiscard]] bool Full() const noexcept {
        return size == capacity;
    }

    [[nodiscard]] bool Empty() const noexcept {
        return size == 0;
    }

    template<typename... Args>
    Expect<void, CircularBufferError> Emplace(Args&&... args) {
        if (Full()) [[unlikely]] {
            return Failure(CircularBufferError::kBufferFull);
        }

        std::byte* slot_ptr = SlotPtr(wt);
        ::new(slot_ptr) T(std::forward<Args>(args)...);

        wt = (wt + 1) % capacity;
        size+=1;

        return Ok();
    }


    Expect<void, Ownership<T, CircularBufferError>> TryWrite(T&& data) {
        if (Full()) [[unlikely]] {
            return OwnershipWithFailure(ownership::Pass(data), CircularBufferError::kBufferFull);
        }

        std::byte* slot_ptr = SlotPtr(wt);
        ::new(slot_ptr) T(umi::ownership::Pass(data));

        wt = (wt + 1) % capacity;
        size+=1;

        return Ok();
    }

    Expect<T, CircularBufferError> Read() noexcept {
        if (Empty()) [[unlikely]] {
            return Failure(CircularBufferError::kBufferEmpty);
        }

        alignas(T) std::byte result[sizeof(T)];
        std::byte* slot_ptr = SlotPtr(rd);
        std::copy(slot_ptr, slot_ptr + sizeof(result), result);

        rd = (rd + 1) % capacity;
        size-=1;

        return Ok(std::move(*reinterpret_cast<T*>(result)));
    }

    ~CBStorage() {

        if constexpr (!std::is_trivially_destructible_v<T>) {
            while (!Empty()) {
                std::ignore = Read();
            }
        }

        delete[] buffer_ptr;
    }

private:
    std::byte* SlotPtr(std::size_t i) {
        return buffer_ptr + i * sizeof(T);
    }

private:
    std::byte* buffer_ptr;
    std::size_t rd, wt;
    std::size_t size;
    std::size_t capacity;
};

} // namespace umi::internal
