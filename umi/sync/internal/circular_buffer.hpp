#pragma once

#include <cstdint>
#include <memory>
#include <umi/concepts/non_void.hpp>
#include <umi/safety/expect.hpp>

namespace umi::internal {

enum class CircularBufferError {
    kBufferFull,
    kBufferEmpty,
};

template<NonVoid T>
class CircularBuffer final {
public:

    explicit CircularBuffer(std::size_t n)
        : buffer(reinterpret_cast<std::byte*>(std::aligned_alloc(alignof(T), sizeof(T) * n)))
        , capacity(n)
        , rd(0)
        , wt(0)
    {}

    Expect<void, CircularBufferError> Push(T&& data) {
        return Ok();
    }

    Expect<T, CircularBufferError> Pop() {

    }

    [[nodiscard]] bool Empty() const noexcept{
        return size == 0;
    }

    ~CircularBuffer() {

    }

private:

    T* Get(std::size_t i) {
        return reinterpret_cast<T*>(buffer.get()) + i;
    }

private:
    std::unique_ptr<std::byte[]> buffer;
    std::size_t rd, wt;
    std::size_t size;
    std::size_t capacity;
};

} // namespace umi::internal
