#pragma once

#include <initializer_list>

#include <umi/sync/chan.hpp>
#include <umi/runtime/co_handle.hpp>


namespace umi {

struct [[nodiscard]] SelectionResult {

};

namespace internal {

class [[nodiscard]] SelectionOp {
private:
    struct IChanOperation {

        virtual ~IChanOperation() = default;
    };

    template<typename T>
    struct ReadingOp : public IChanOperation {
        ChanStatePtr<T> chan;
        alignas(T) std::byte readed[sizeof(T)];
    };


    template<typename T>
    struct WriteOp : public IChanOperation {
        ChanStatePtr<T> chan;
    };

public:

    SelectionOp(const SelectionOp&) = delete;
    SelectionOp& operator=(const SelectionOp&) = delete;
    SelectionOp(SelectionOp&& other) noexcept;

private:
    std::unique_ptr<IChanOperation> type_erased;
};

} // namespace internal

struct [[nodiscard]] SelectAwaiter {
public:

    explicit SelectAwaiter(std::initializer_list<internal::SelectionOp> operations_list)
        : ops(ownership::Pass(operations_list))
        , done(false)
    {}

    bool await_ready() {
        return done.load();
    }

    void await_suspend(CoHandle caller) {

    }

    SelectionResult await_resume() {
        return {};
    }

private:
    std::vector<internal::SelectionOp> ops;
    std::atomic<bool> done;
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
    return SelectAwaiter(ownership::Pass(ops));
}

} // namespace umi
