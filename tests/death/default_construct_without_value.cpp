// Adding a component that is not default-constructible without a value is a programmer error.

#include <bytee/ecs/archetype.hpp>

namespace {

struct NeedsValue {
    explicit NeedsValue(int value_)
        : value(value_) {}
    int value;
};

} // namespace

int main() {
    auto archetype = bytee::ecs::make_archetype<NeedsValue>();
    archetype.push(bytee::ecs::Entity{.index = 0, .generation = 1}); // nothing to construct NeedsValue from
    return 0;
}
