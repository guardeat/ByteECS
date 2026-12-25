#pragma once

// The name of a type at compile time, taken from the compiler's pretty function signature.

#include <cstddef>
#include <string_view>

namespace bytee::ecs::detail {

template <class Type_>
[[nodiscard]] constexpr std::string_view raw_type_name() noexcept {
#if defined(__clang__) || defined(__GNUC__)
    return __PRETTY_FUNCTION__;
#elif defined(_MSC_VER)
    return __FUNCSIG__;
#else
    return {};
#endif
}

// A known type whose position in raw_type_name() gives the prefix and suffix around any type's name. A built-in one:
// GCC leaves out the namespace of types declared next to raw_type_name().
using TypeNameProbe = double;

inline constexpr std::string_view k_probe_name = "double";

[[nodiscard]] consteval std::size_t type_name_prefix_length() noexcept {
    return raw_type_name<TypeNameProbe>().find(k_probe_name);
}

[[nodiscard]] consteval std::size_t type_name_suffix_length() noexcept {
    const std::string_view probe = raw_type_name<TypeNameProbe>();
    return probe.size() - probe.find(k_probe_name) - k_probe_name.size();
}

} // namespace bytee::ecs::detail

namespace bytee::ecs {

// The fully qualified name of `Type_`, e.g. "game::Position" (MSVC's "struct " / "class " / "enum " prefixes are
// removed). Spelling may differ between compilers; do not persist it.
template <class Type_>
[[nodiscard]] consteval std::string_view type_name() noexcept {
    constexpr std::string_view raw = detail::raw_type_name<Type_>();
    static_assert(!raw.empty(), "type_name: unsupported compiler");
    constexpr std::size_t prefix = detail::type_name_prefix_length();
    constexpr std::size_t suffix = detail::type_name_suffix_length();
    std::string_view name = raw.substr(prefix, raw.size() - prefix - suffix);
    for (const std::string_view keyword :
         {std::string_view{"struct "}, std::string_view{"class "}, std::string_view{"enum "}}) {
        if (name.starts_with(keyword)) {
            name.remove_prefix(keyword.size());
        }
    }
    return name;
}

} // namespace bytee::ecs
