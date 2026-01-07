#pragma once

#include <cstddef>
#include <utility>

namespace umi::internal {

template<typename Callback>
class Storage final {
public:

    Storage(Callback&& cb)
    {
        ::new(GetCallbackBuffer()) Callback(std::forward<Callback>(cb));
        is_callback_engaged_ = true;
    }

    Storage() = delete;
    Storage(const Storage&) = delete;
    Storage& operator=(const Storage&) = delete;
    Storage& operator=(Storage&&) = delete;

    void* GetCallbackBuffer() {
        return static_cast<void*>(+callback_buf_);
    }

    Callback& GetCallback() {
        return *reinterpret_cast<Callback*>(GetCallbackBuffer());
    }

    void InvokeCallback() && {
        GetCallback()();
        is_callback_engaged_ = false;
    }

    void Cancel() && {
        is_callback_engaged_ = false;
        DestroyCallback();
    }

    bool IsCallbackEngaged() const {
        return is_callback_engaged_;
    }

    void DestroyCallback() {
        is_callback_engaged_ = false;
        GetCallback().~Callback();
    }

private:
    alignas(Callback) std::byte callback_buf_[sizeof(Callback)];
    bool is_callback_engaged_;
};

} // namespace common::internal

