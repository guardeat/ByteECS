// Copying an entity with a component that cannot be copied asserts.

#include <bytee/ecs/ecs.hpp>

#include <memory>
#include <vector>

int main() {
    bytee::ecs::World world;
    const std::vector entities{world.create<std::unique_ptr<int>>()};
    static_cast<void>(world.bulk().copy(world, entities));
}
