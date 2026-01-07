#pragma once

#include <coroutine>

namespace umi {

using CoHandle = std::coroutine_handle<>;
static_assert(sizeof(CoHandle) == sizeof(void*));

}  // namespace umi
