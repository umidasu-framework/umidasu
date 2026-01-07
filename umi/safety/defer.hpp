#pragma once

#include <utility>
#include <umi/safety/expect.hpp>
#include <umi/safety/internal/defer_storage.hpp>

namespace umi {

enum class DeferUsageError {
    kAlreadyCleaned,
};

template<typename Callback = void()>
class Defer final {
public:

    explicit Defer(Callback&& cb)
        : storage_(std::move(cb))
    {}

    Defer(const Defer&) = delete;
    Defer& operator=(const Defer&) = delete;
    Defer& operator=(Defer&&) = delete;
    Defer(Defer&& other) = delete;

    Expect<void, DeferUsageError> Invoke() && {
        if (!storage_.IsCallbackEngaged()) {
            // TODO: scrap stacktrace
            return Failure(DeferUsageError::kAlreadyCleaned);
        }

        std::move(storage_).GetCallback()();

        return Ok();
    }

    Expect<void, DeferUsageError> Cancel() && {
        if (!storage_.IsCallbackEngaged()) {
            // TODO: scrap stacktrace
            return Failure(DeferUsageError::kAlreadyCleaned);
        }
        std::move(storage_).Cancel();
        return Ok();
    }

    ~Defer() {
        if (storage_.IsCallbackEngaged()) {
            storage_.GetCallback()();
        }
    }
private:
    internal::Storage<Callback> storage_;
};

} // namespace umi
