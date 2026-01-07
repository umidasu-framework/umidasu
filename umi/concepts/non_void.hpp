#pragma once

#include <type_traits>

namespace umi {

template<typename T>
concept NonVoid = !std::is_same_v<T, void>;

} // namespace umi
