// Signature -> value map with superset queries.

#include <bytee/ecs/detail/signature_index.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <string>
#include <vector>

namespace ecs = bytee::ecs;
using ecs::TypeId;

namespace {

std::vector<std::string> supersets(ecs::detail::SignatureIndex<std::string>& index, std::vector<TypeId> types) {
    std::vector<std::string*> found;
    index.supersets(types, found);
    std::vector<std::string> names;
    for (const std::string* value : found) {
        names.push_back(*value);
    }
    std::ranges::sort(names);
    return names;
}

} // namespace

TEST_CASE("Signatures are found regardless of order and duplicates") {
    ecs::detail::SignatureIndex<std::string> index;
    const std::array<TypeId, 2> ab{2, 1};
    index.insert(ab, "ab");
    const std::array<TypeId, 3> ab_shuffled{1, 2, 1};
    REQUIRE(index.find(ab_shuffled) != nullptr);
    CHECK(*index.find(ab_shuffled) == "ab");
    const std::array<TypeId, 1> a{1};
    CHECK(index.find(a) == nullptr);
}

TEST_CASE("Inserting an existing signature keeps the stored value") {
    ecs::detail::SignatureIndex<std::string> index;
    const std::array<TypeId, 2> ab{1, 2};
    std::string& first = index.insert(ab, "first");
    std::string& second = index.insert(ab, "second");
    CHECK(&first == &second);
    CHECK(second == "first");
    CHECK(index.size() == 1);
}

TEST_CASE("Superset queries return every signature containing all requested types") {
    ecs::detail::SignatureIndex<std::string> index;
    index.insert(std::array<TypeId, 1>{1}, "a");
    index.insert(std::array<TypeId, 2>{1, 2}, "ab");
    index.insert(std::array<TypeId, 2>{2, 3}, "bc");
    index.insert(std::array<TypeId, 3>{1, 2, 3}, "abc");

    CHECK(supersets(index, {1}) == std::vector<std::string>{"a", "ab", "abc"});
    CHECK(supersets(index, {2, 1}) == std::vector<std::string>{"ab", "abc"});
    CHECK(supersets(index, {3}) == std::vector<std::string>{"abc", "bc"});
    CHECK(supersets(index, {4}).empty());
    CHECK(supersets(index, {}) == std::vector<std::string>{"a", "ab", "abc", "bc"});

    const auto& readonly = index;
    std::vector<const std::string*> found;
    readonly.supersets(std::array<TypeId, 1>{3}, found);
    CHECK(found.size() == 2);
}

TEST_CASE("Values keep their addresses while the index grows and when it moves") {
    ecs::detail::SignatureIndex<std::string> index;
    std::string* first = &index.insert(std::array<TypeId, 1>{0}, "first");
    for (TypeId id = 1; id < 1000; ++id) {
        index.insert(std::array<TypeId, 1>{id}, std::to_string(id));
    }
    CHECK(index.find(std::array<TypeId, 1>{0}) == first);
    ecs::detail::SignatureIndex<std::string> moved = std::move(index);
    CHECK(moved.find(std::array<TypeId, 1>{0}) == first);
}
