#pragma once

// FNV-1a: a small, fast, compile-time string hash (used for type ids).

#include <concepts>
#include <cstdint>
#include <string_view>

namespace bytee::ecs::detail {

template <class Hash_>
concept Fnv1aHash = std::same_as<Hash_, uint32_t> || std::same_as<Hash_, uint64_t>;

template <Fnv1aHash Hash_>
struct Fnv1aParameters;

template <>
struct Fnv1aParameters<uint32_t> {
    static constexpr uint32_t k_offset_basis = 0x811c9dc5u;
    static constexpr uint32_t k_prime = 0x01000193u;
};

template <>
struct Fnv1aParameters<uint64_t> {
    static constexpr uint64_t k_offset_basis = 0xcbf29ce484222325ull;
    static constexpr uint64_t k_prime = 0x00000100000001b3ull;
};

template <Fnv1aHash Hash_ = uint64_t>
[[nodiscard]] constexpr Hash_ fnv1a(std::string_view text) noexcept {
    Hash_ hash = Fnv1aParameters<Hash_>::k_offset_basis;
    for (const char c : text) {
        hash = (hash ^ static_cast<Hash_>(static_cast<unsigned char>(c))) * Fnv1aParameters<Hash_>::k_prime;
    }
    return hash;
}

} // namespace bytee::ecs::detail
