// Using a destroyed entity's handle is a programmer error, reported with the handle.

#include <bytee/ecs/world.hpp>

namespace {

struct Position {
    float x = 0.0f;
};

} // namespace

int main() {
    bytee::ecs::World world;
    const bytee::ecs::Entity entity = world.create<Position>();
    world.destroy(entity);
    static_cast<void>(world.get<Position>(entity));
    return 0;
}
