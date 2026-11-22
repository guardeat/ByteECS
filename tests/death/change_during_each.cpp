// Structural changes inside each() would invalidate the iteration: asserted.

#include <bytee/ecs/world.hpp>

namespace {

struct Position {
    float x = 0.0f;
};

} // namespace

int main() {
    bytee::ecs::World world;
    static_cast<void>(world.create<Position>());
    world.each<bytee::ecs::Entity>([&world](bytee::ecs::Entity entity) { world.destroy(entity); });
    return 0;
}
