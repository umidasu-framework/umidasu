#include <gtest/gtest.h>
#include <umi/safety/expect.hpp>
#include <umi/safety/ownership.hpp>

enum class ErrorCode {
    kTerribleError,
};

class NonCopyable {
public:
    explicit NonCopyable(int v)
        : value(v)
    {}

    NonCopyable(NonCopyable&& nc)
        : value(std::exchange(nc.value, 0))
    {}

    NonCopyable(const NonCopyable&) = delete;
    int Val() const {
        return value;
    }
private:
    int value;
};

TEST(UmiRetry, OwnershipBasic) {

    auto Func = [] (NonCopyable nc) -> umi::Expect<void, umi::Ownership<NonCopyable, ErrorCode>> {
        return umi::OwnershipWithFailure(umi::ownership::Pass(nc), ErrorCode::kTerribleError);
    };

    NonCopyable nc(10);
    if (auto res = Func(umi::ownership::Pass(nc)); res.Failed()) {
        auto&& [nc, reason] = umi::ownership::Invade(res).Recover();
        ASSERT_EQ(nc.Val(), 10) << "We must recover our nc object";
        ASSERT_EQ(reason, ErrorCode::kTerribleError);
    }

}
