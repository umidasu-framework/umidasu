#include <gtest/gtest.h>
#include <type_traits>
#include <umi/sync/internal/circular_buffer.hpp>

using CBErr = umi::internal::CircularBufferError;

TEST(UmiSyncInternal, CBStorageBasic) {
    constexpr std::size_t kBufferCapacity = 5;
    umi::internal::CBStorage<int> buf(kBufferCapacity);

    ASSERT_TRUE(buf.Empty()) << "buf must be empty";
    ASSERT_FALSE(buf.Full()) << "buf must be empty";

    for (std::size_t i = 0; i < kBufferCapacity - 1; i++) {
        ASSERT_TRUE(buf.Emplace(i)) << "Must be inserted " << i;
        ASSERT_FALSE(buf.Empty()) << "Buffer must be not empty" << i;
        ASSERT_FALSE(buf.Full()) << "we didn't fill the buffer yet" << i;
    }

    ASSERT_TRUE(buf.Emplace(kBufferCapacity-1)) << "Must be inserted";
    ASSERT_TRUE(buf.Full()) << "Buffer must be full";

    ASSERT_EQ(buf.Emplace(kBufferCapacity), umi::Failure(CBErr::kBufferFull)) << "Expected error";

    std::size_t etalon = 0;
    while (!buf.Empty()) {
        if (auto rdd = buf.Read(); rdd) {
            ASSERT_EQ(rdd.Value(), etalon) << "Bad elements order";
            etalon+=1;
        } else {
            GTEST_FAIL() << "Error is not expected";
        }
    }

    ASSERT_TRUE(buf.Empty()) << "Buffer must be empty";
    ASSERT_EQ(buf.Read(), umi::Failure(CBErr::kBufferEmpty));
}

class NonTrivial {
public:
    explicit NonTrivial(int value)
        : data(value)
    {}

    NonTrivial(const NonTrivial&) =  delete;
    NonTrivial& operator=(const NonTrivial&) = delete;
    NonTrivial(NonTrivial&& other)
        : data(std::exchange(other.data, 0))
    {}

    NonTrivial& operator=(NonTrivial&& other) {
        if (&other != this) {
            this->data = std::exchange(other.data, 0);
        }
        return *this;
    }

    bool operator==(const NonTrivial& other) const {
        return other.data == data;
    }
private:
    std::mutex mutex;
    int data;
};

TEST(UmiSyncInternal, CBStorageNonCopyable) {
    constexpr std::size_t kBufferCapacity = 5;
    umi::internal::CBStorage<NonTrivial> buf(kBufferCapacity);

    ASSERT_TRUE(buf.Empty()) << "buf must be empty";
    ASSERT_FALSE(buf.Full()) << "buf must be empty";

    for (std::size_t i = 0; i < kBufferCapacity - 1; i++) {
        ASSERT_TRUE(buf.Emplace(i)) << "Must be inserted " << i;
        ASSERT_FALSE(buf.Empty()) << "Buffer must not be empty" << i;
        ASSERT_FALSE(buf.Full()) << "we didn't fill the buffer yet" << i;
    }

    ASSERT_TRUE(buf.Emplace(kBufferCapacity-1)) << "Must be inserted";
    ASSERT_TRUE(buf.Full()) << "Buffer must be full";

    ASSERT_EQ(buf.Emplace(kBufferCapacity), umi::Failure(CBErr::kBufferFull)) << "Expected error";

    std::size_t i = 0;
    NonTrivial etalon(i);
    while (!buf.Empty()) {
        if (auto rdd = buf.Read(); rdd) {
            ASSERT_EQ(rdd.Value(), etalon) << "Bad elements order";
            etalon = NonTrivial(++i);
        } else {
            GTEST_FAIL() << "Error is not expected";
        }
    }

    ASSERT_TRUE(buf.Empty()) << "Buffer must be empty";
    ASSERT_EQ(buf.Read(), umi::Failure(CBErr::kBufferEmpty));
}

TEST(UmiSyncInternal, CBStorageIsNotCopyable) {
    umi::internal::CBStorage<int> a(3);
    static_assert(!std::is_move_assignable_v<decltype(a)>);
    static_assert(!std::is_move_constructible_v<decltype(a)>);
}

TEST(UmiSyncInternal, CBStorageIsNotMovable) {
    umi::internal::CBStorage<int> a(3);
    static_assert(!std::is_move_assignable_v<decltype(a)>);
    static_assert(!std::is_move_constructible_v<decltype(a)>);
}

