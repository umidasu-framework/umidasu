#pragma once

#include <umi/sync/chan.hpp>
#include <umi/runtime/co_handle.hpp>

#include <initializer_list>

namespace umi {


struct SelectionResult {

};

namespace internal {

struct SelectionOp {

};

} // namespace internal

struct [[nodiscard]] SelectAwaiter {
public:

    bool await_ready() {
        return false;
    }

    void await_suspend(CoHandle caller) {

    }

    SelectionResult await_resume() {
        return {};
    }

private:

};


template<typename T>
internal::SelectionOp CaseRead(RChan<T> rchan) {
    return {};
}

template<typename T>
internal::SelectionOp CaseWrite(WChan<T> wchan, T&& data) {
    return {};
}

SelectAwaiter Select(std::initializer_list<internal::SelectionOp> ops) {
    return SelectAwaiter{};
}

} // namespace umi
