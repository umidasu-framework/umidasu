#include <gtest/gtest.h>
#include <umi/safety/expect.hpp>

enum class ErrorSet {
    kExample
};

umi::Expect<int, ErrorSet> MustSuccess(int value, ErrorSet errs, bool success) {
    if (success) {
        return umi::Ok<int>(std::in_place, value);
    }
    return umi::Failure(ErrorSet::kExample);
}

umi::Expect<void, ErrorSet> VoidOrError(bool success) {
    if (success) {
        return umi::Ok();
    }
    return umi::Failure(ErrorSet::kExample);
}

TEST(UmiExpect, Construction) {
    int val = MustSuccess(12, ErrorSet::kExample, true).OrCrashProgram()
        << __FILE__ << " condition mismatch" << std::endl;
    ASSERT_EQ(val, 12);
    ASSERT_TRUE(MustSuccess(21, ErrorSet::kExample, true));
    ASSERT_FALSE(MustSuccess(21, ErrorSet::kExample, false));

    {
        auto res = VoidOrError(true);
        ASSERT_TRUE(res.Succeed());
        ASSERT_TRUE(!res.Failed());
    }

    if (auto res = VoidOrError(false); res.Failed()) {
        ASSERT_TRUE(!res.Succeed());
        ASSERT_TRUE(res.Failed());
        const ErrorSet err = res.GetFailure();
        ASSERT_EQ(err, ErrorSet::kExample);
    }
}

TEST(UmiExpect, Termination) {
    EXPECT_DEATH(MustSuccess(12, ErrorSet::kExample, false).OrCrashProgram() << 3232423, "3232423");
    EXPECT_DEATH(VoidOrError(false).OrCrashProgram() << 46546733, "46546733");
}


struct Struct {} structure;

umi::Expect<Struct*, ErrorSet> Func() {
    return umi::Ok(&structure);
}

TEST(UmiExpect, CorrectCompilation) {
    Struct* s = Func().Value();
}

