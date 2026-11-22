#pragma once

// Maps component signatures (sets of TypeId, stored sorted) to values (archetypes), with an inverted index from each
// type to the signatures containing it, for fast superset queries ("every archetype with Position and Velocity").
// Values have stable addresses for the lifetime of the index (also across moves of the index). Replaces the
// original inverted_map (generic over element types, and throwing from erase).

#include <bytee/ecs/type_id.hpp>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

namespace bytee::ecs::detail {

template <class Value_>
class SignatureIndex {
private:
    using Signature = std::vector<TypeId>; // sorted, no duplicates

    struct SignatureHash {
        using is_transparent = void;
        [[nodiscard]] std::size_t operator()(std::span<const TypeId> signature) const noexcept {
            std::size_t seed = 0xcbf29ce484222325ull;
            for (const TypeId id : signature) {
                seed ^= std::hash<TypeId>{}(id) + 0x9e3779b97f4a7c15ull + (seed << 6) + (seed >> 2);
            }
            return seed;
        }
        [[nodiscard]] std::size_t operator()(const Signature& signature) const noexcept {
            return (*this)(std::span<const TypeId>{signature});
        }
    };

    struct SignatureEqual {
        using is_transparent = void;
        [[nodiscard]] bool operator()(std::span<const TypeId> a, std::span<const TypeId> b) const noexcept {
            return std::ranges::equal(a, b);
        }
    };

    // A signature in canonical form: the input itself when already sorted and unique, otherwise a sorted copy.
    class Canonical {
    private:
        std::vector<TypeId> storage_;
        std::span<const TypeId> view_;

    public:
        explicit Canonical(std::span<const TypeId> signature) {
            if (std::ranges::is_sorted(signature) && std::ranges::adjacent_find(signature) == signature.end()) {
                view_ = signature;
                return;
            }
            storage_.assign(signature.begin(), signature.end());
            std::ranges::sort(storage_);
            storage_.erase(std::ranges::unique(storage_).begin(), storage_.end());
            view_ = storage_;
        }

        [[nodiscard]] std::span<const TypeId> view() const noexcept { return view_; }
    };

    using Map = std::unordered_map<Signature, Value_, SignatureHash, SignatureEqual>; // node-based: stable values
    using Entry = typename Map::value_type;

    Map entries_;
    std::unordered_map<TypeId, std::vector<Entry*>> containing_; // type -> entries whose signature has it

public:
    SignatureIndex() = default;
    SignatureIndex(const SignatureIndex&) = delete;
    SignatureIndex& operator=(const SignatureIndex&) = delete;
    SignatureIndex(SignatureIndex&&) noexcept = default;
    SignatureIndex& operator=(SignatureIndex&&) noexcept = default;

    // The value for `signature` (any order, duplicates ignored), or null.
    [[nodiscard]] Value_* find(std::span<const TypeId> signature) {
        const Canonical canonical{signature};
        const auto it = entries_.find(canonical.view());
        return it != entries_.end() ? &it->second : nullptr;
    }

    // Adds `value` for `signature` unless present; returns the stored value either way.
    Value_& insert(std::span<const TypeId> signature, Value_ value) {
        const Canonical canonical{signature};
        if (const auto it = entries_.find(canonical.view()); it != entries_.end()) {
            return it->second;
        }
        const std::span<const TypeId> key = canonical.view();
        auto [it, inserted] = entries_.emplace(Signature(key.begin(), key.end()), std::move(value));
        for (const TypeId id : it->first) {
            containing_[id].push_back(&*it);
        }
        return it->second;
    }

    // Every value whose signature contains all of `types` (all values for an empty list), appended to `out`.
    void supersets(std::span<const TypeId> types, std::vector<Value_*>& out) { collect(*this, types, out); }
    void supersets(std::span<const TypeId> types, std::vector<const Value_*>& out) const { collect(*this, types, out); }

    [[nodiscard]] std::size_t size() const noexcept { return entries_.size(); }
    [[nodiscard]] bool empty() const noexcept { return entries_.empty(); }

private:
    template <class Self_, class Pointer_>
    static void collect(Self_& self, std::span<const TypeId> types, std::vector<Pointer_>& out) {
        const Canonical canonical{types};
        const std::span<const TypeId> query = canonical.view();
        if (query.empty()) {
            for (auto& entry : self.entries_) {
                out.push_back(&entry.second);
            }
            return;
        }
        // Scan the shortest posting list; check each candidate for the other types.
        const std::vector<Entry*>* shortest = nullptr;
        for (const TypeId id : query) {
            const auto it = self.containing_.find(id);
            if (it == self.containing_.end()) {
                return; // no signature has this type
            }
            if (shortest == nullptr || it->second.size() < shortest->size()) {
                shortest = &it->second;
            }
        }
        for (Entry* entry : *shortest) {
            if (std::ranges::includes(entry->first, query)) {
                out.push_back(&entry->second);
            }
        }
    }
};

} // namespace bytee::ecs::detail
