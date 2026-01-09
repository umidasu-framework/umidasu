#include <gtest/gtest.h>
#include <umi/sync/internal/circular_buffer.hpp>

template<umi::NonVoid T>
using CircularBuffer = umi::internal::CircularBuffer<T>;

TEST(Sync, CircularBufferBasic) {
    CircularBuffer<int> buf(5);
    if (auto res = buf.Pop(); res) {
        int value = std::move(res).Value();
    } else {
       auto err = res.Error();
    }
}
