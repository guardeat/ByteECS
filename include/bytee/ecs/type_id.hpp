#pragma once

// Compile-time type identity: the FNV-1a hash of the type's name. `const` and references are ignored, so
// type_id_v<const Position&> == type_id_v<Position> (queries ask for `const T` to read only).

#include <bytee/ecs/detail/fnv1a.hpp>
#include <bytee/ecs/detail/type_name.hpp>

#include <cstdint>
#include <type_traits>

namespace bytee::ecs {

using TypeId = uint64_t;

template <class Type_>
[[nodiscard]] consteval TypeId type_id() noexcept {
    return detail::fnv1a<TypeId>(type_name<std::remove_cvref_t<Type_>>());
}

template <class Type_>
inline constexpr TypeId type_id_v = type_id<Type_>();

} // namespace bytee::ecs
