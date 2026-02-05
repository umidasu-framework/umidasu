#pragma once

#include <atomic>
#include <umi/runtime/co_handle.hpp>

namespace umi::internal {

struct WaitSlot;
using WSlotPtr = WaitSlot*;

struct WaitSlot {
    WSlotPtr next;
    WSlotPtr prev;
    CoHandle caller;
    std::atomic<ssize_t>* select_winner = nullptr;
    ssize_t curr_index = -1;
};

struct WaitQueue {
    WSlotPtr sentinel_front = nullptr;
    WSlotPtr sentinel_back = nullptr;
};

inline bool Empty(WaitQueue* wq) noexcept {
    return wq->sentinel_front == nullptr && wq->sentinel_back == nullptr;
}

inline void PushFront(WaitQueue* wq, WaitSlot* ws) {
    if (wq->sentinel_front == nullptr && wq->sentinel_back == nullptr) {
        wq->sentinel_front = wq->sentinel_back = ws;
        ws->prev = ws->next = nullptr;
        return;
    }

    ws->next = wq->sentinel_front;
    ws->prev = nullptr;
    wq->sentinel_front = ws;
}

inline WaitSlot* PopFront(WaitQueue* wq) noexcept {
    if (wq->sentinel_front == nullptr && wq->sentinel_back == nullptr) {
        return nullptr;
    }

    if (wq->sentinel_front == wq->sentinel_back) {
        WaitSlot* result = wq->sentinel_front;
        wq->sentinel_front = wq->sentinel_back = nullptr;
        result->prev = result->next = nullptr;
        return result;
    }

    WaitSlot* result = wq->sentinel_front;
    wq->sentinel_front = result->next;
    wq->sentinel_front->prev = nullptr;

    return result;
}

inline void PushBack(WaitQueue* wq, WaitSlot* ws) noexcept {
    if (wq->sentinel_back == nullptr) {
        wq->sentinel_front = wq->sentinel_back = ws;
        ws->prev = ws->next = nullptr;
        return;
    }

    ws->prev = wq->sentinel_back;
    ws->next = nullptr;
    wq->sentinel_back->next = ws;
    wq->sentinel_back = ws;
}

inline WaitSlot* PopBack(WaitQueue* wq) noexcept {
    if (wq->sentinel_back == nullptr) {
        return nullptr;
    }

    WaitSlot* result = wq->sentinel_back;

    if (wq->sentinel_front == wq->sentinel_back) {
        wq->sentinel_front = wq->sentinel_back = nullptr;
    } else {
        wq->sentinel_back = result->prev;
        wq->sentinel_back->next = nullptr;
    }

    result->prev = result->next = nullptr;
    return result;
}

inline void Unlink(WaitQueue* wq, WaitSlot* ws) noexcept {
    if (ws->prev == nullptr && ws->next == nullptr && wq->sentinel_front != ws) {
        return;
    }

    if (ws->prev) {
        ws->prev->next = ws->next;
    } else {
        wq->sentinel_front = ws->next;
    }

    if (ws->next) {
        ws->next->prev = ws->prev;
    } else {
        wq->sentinel_back = ws->prev;
    }

    ws->prev = nullptr;
    ws->next = nullptr;
}

} // namespace umi::internal
