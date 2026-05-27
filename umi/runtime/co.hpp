#pragma once

#include <coroutine>
#include <exception>
#include <new>
#include <type_traits>

#include <umi/runtime/internal/sched_task.hpp>
#include <umi/runtime/co_handle.hpp>
#include <umi/runtime/scheduler.hpp>
#include <umi/safety/expect.hpp>

namespace umi {

template <typename T>
class Co final {
public:
    class promise_type;

    ~Co();

    Co(Co&& other) noexcept
        : handle(std::exchange(other.handle, nullptr))
        , related_task(std::exchange(other.related_task, nullptr))
    {}

    Co& operator=(Co&& other) noexcept {
        if (this != &other) {
            if (handle) {
                Destroy();
            }
            handle = std::exchange(other.handle, nullptr);
            related_task = std::exchange(other.related_task, nullptr);
        }
        return *this;
    }

    bool await_ready() noexcept;
    void await_suspend(CoHandle c);
    T await_resume();

    CoHandle GetHandle() const;

    internal::SchedTask* InternalSchedTask() const {
        return related_task;
    }

private:

    Co(std::coroutine_handle<promise_type> h, internal::SchedTask* related_task);
    void Destroy();
    promise_type& GetPromise();

private:
    friend class promise_type;
    std::coroutine_handle<promise_type> handle;
    mutable internal::SchedTask* related_task;
};

template <>
class Co<void> final {
public:

    class promise_type;

    ~Co();

    Co(Co&& other) noexcept
        : handle(std::exchange(other.handle, nullptr))
        , related_task(std::exchange(other.related_task, nullptr))
    {}

    Co& operator=(Co&& other) noexcept {
        if (this != &other) {
            if (handle) {
                Destroy();
            }
            handle = std::exchange(other.handle, nullptr);
            related_task = std::exchange(other.related_task, nullptr);
        }
        return *this;
    }

    bool await_ready() noexcept;
    void await_suspend(CoHandle c);
    void await_resume();

    CoHandle GetHandle() const;

    internal::SchedTask* InternalSchedTask() const {
        return related_task;
    }

private:
    Co(std::coroutine_handle<promise_type> h, internal::SchedTask* sched_task);
    void Destroy();
    promise_type& GetPromise();

private:
    friend class promise_type;
    std::coroutine_handle<promise_type> handle;
    mutable internal::SchedTask* related_task;
};

template <typename T>
class Co<T>::promise_type : public internal::SchedTask {
public:
    Co<T> get_return_object();
    std::suspend_always initial_suspend() noexcept;
    std::suspend_always final_suspend() noexcept;
    void unhandled_exception() noexcept;
    void return_value(T&& arg) noexcept(std::is_nothrow_constructible_v<T, T&&>);
    T& Value() &;
    T&& Value() &&;
    void SetContinuation(CoHandle handle);

private:
    std::exception_ptr exception = nullptr;
    CoHandle continuation;
    alignas(T) std::byte storage[sizeof(T)];
    bool constructed = false;
};

class Co<void>::promise_type : public internal::SchedTask {
public:
    Co<void> get_return_object();

    std::suspend_always initial_suspend() noexcept;
    std::suspend_always final_suspend() noexcept;
    void unhandled_exception() noexcept;
    void return_void();

    void SetContinuation(CoHandle handle);

private:
    std::exception_ptr exception = nullptr;
    CoHandle continuation;
};

template <typename T>
Co<T>::Co(std::coroutine_handle<promise_type> h, internal::SchedTask* sched_task)
    : handle(h)
    , related_task(sched_task)
{}

template <typename T>
Co<T>::~Co() {
    Destroy();
}

template <typename T>
void Co<T>::Destroy() {
    if (handle && handle.done()) {
        handle.destroy();
    }
}

template <typename T>
bool Co<T>::await_ready() noexcept {
    return false;
}

template <typename T>
void Co<T>::await_suspend(CoHandle c) {
    GetPromise().SetContinuation(c);
    // TODO: POST INTO STEALING DEQUE
    GetScheduler().Post(related_task);
}

template <typename T>
T Co<T>::await_resume() {
    T result = std::move(handle.promise().Value());
    if (handle.done()) {
        handle.destroy();
        handle = {};
    }
    return result;
}

template <typename T>
CoHandle Co<T>::GetHandle() const {
    return handle;
}

template <typename T>
typename Co<T>::promise_type& Co<T>::GetPromise() {
    return handle.promise();
}

inline Co<void>::Co(std::coroutine_handle<promise_type> h, internal::SchedTask* sched_task)
    : handle(h)
    , related_task(sched_task)
{}

inline Co<void>::~Co() {
    Destroy();
}

inline void Co<void>::Destroy() {
    if (handle && handle.done()) {
        handle.destroy();
    }
}

inline bool Co<void>::await_ready() noexcept {
    return false;
}

inline void Co<void>::await_suspend(CoHandle c) {
    GetPromise().SetContinuation(c);
    GetScheduler().Post(related_task);
}

inline void Co<void>::await_resume() {
    if (handle.done()) {
        handle.destroy();
        handle = {};
    }
}

inline CoHandle Co<void>::GetHandle() const {
    return handle;
}

inline Co<void>::promise_type& Co<void>::GetPromise() {
    return handle.promise();
}

template <typename T>
Co<T> Co<T>::promise_type::get_return_object() {
    Init(*this);
    return Co<T>(std::coroutine_handle<promise_type>::from_promise(*this),
                 reinterpret_cast<internal::SchedTask*>(this));
}

template <typename T>
std::suspend_always Co<T>::promise_type::initial_suspend() noexcept {
    return {};
}

template <typename T>
std::suspend_always Co<T>::promise_type::final_suspend() noexcept {
    if (continuation) {
        GetScheduler().Post(continuation);
    }
    return {};
}

template <typename T>
void Co<T>::promise_type::unhandled_exception() noexcept {
    exception = std::current_exception();
}

template <typename T>
void Co<T>::promise_type::return_value(T&& arg) noexcept(std::is_nothrow_constructible_v<T, T&&>) {
    new (&storage) T(std::forward<T>(arg));
    constructed = true;
}

template <typename T>
T& Co<T>::promise_type::Value() & {
    if (exception) {
        std::rethrow_exception(exception);
    }
    return *std::launder(reinterpret_cast<T*>(storage));
}

template <typename T>
T&& Co<T>::promise_type::Value() && {
    if (exception) {
        std::rethrow_exception(exception);
    }
    return std::move(*std::launder(reinterpret_cast<T*>(storage)));
}

template <typename T>
void Co<T>::promise_type::SetContinuation(CoHandle h) {
    continuation = h;
}

inline Co<void> Co<void>::promise_type::get_return_object() {
    Init(*this);
    return Co<void>(std::coroutine_handle<promise_type>::from_promise(*this),
                    reinterpret_cast<internal::SchedTask*>(this));
}

inline std::suspend_always Co<void>::promise_type::initial_suspend() noexcept {
    return {};
}

inline std::suspend_always Co<void>::promise_type::final_suspend() noexcept {
    if (continuation) {
        GetScheduler().Post(continuation);
    }
    return {};
}

inline void Co<void>::promise_type::unhandled_exception() noexcept {
    exception = std::current_exception();
}

inline void Co<void>::promise_type::return_void() {
}

inline void Co<void>::promise_type::SetContinuation(CoHandle h) {
    continuation = h;
}

template<typename T, typename Err>
using CoExpect = Co<Expect<T, Err>>;

}  // namespace umi

