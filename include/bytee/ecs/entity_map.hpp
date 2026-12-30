#pragma once

// Which copy belongs to which entity, after Bulk::copy(). Components that hold entities use it to point to the copies:
//
//     struct Target {
//         Entity entity;
//         void remap_entities(const EntityMap& copies) { entity = copies(entity); }
//     };
//
// A component without that function keeps the entities it holds.

#include <bytee/ecs/entity.hpp>

#include <algorithm>
#include <cstddef>
#include <span>
#include <vector>

namespace bytee::ecs {

class EntityMap {
private:
    struct Entry {
        Entity original;
        Entity copy;
    };

    std::vector<Entry> entries_; // sorted by original
    bool same_world_ = false;

public:
    // `copies[i]` is the copy of `originals[i]`; `same_world`: both live in one world.
    EntityMap(std::span<const Entity> originals, std::span<const Entity> copies, bool same_world)
        : same_world_(same_world) {
        entries_.reserve(originals.size());
        for (std::size_t i = 0; i < originals.size(); ++i) {
            entries_.push_back({originals[i], copies[i]});
        }
        std::ranges::sort(entries_, {}, &Entry::original);
    }

    // The copy of `original`. An entity that was not copied stays what it is in the same world, and becomes the invalid
    // entity in another one, where its handle would mean nothing (or somebody else).
    [[nodiscard]] Entity operator()(Entity original) const noexcept {
        const auto found = std::ranges::lower_bound(entries_, original, {}, &Entry::original);
        if (found != entries_.end() && found->original == original) {
            return found->copy;
        }
        return same_world_ ? original : Entity{};
    }
};

} // namespace bytee::ecs
