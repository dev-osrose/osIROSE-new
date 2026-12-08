#pragma once

#include "hash.h"
#include "entity.h"
#include "components/position.h"

#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <tuple>

class EntitySystem;

class Nearby {
  public:
    void add_entity(Registry& registry, Entity entity);
    void remove_entity(Registry& registry, Entity entity);
    // Whether the entity is listed in the grid at its position: in view.
    bool is_listed(const Registry& registry, Entity entity) const;
    
    bool is_nearby(const EntitySystem& entitySystem, Entity first, Entity second) const;
    
    // returns a sorted vector, it's useful for std::set_difference
    std::vector<Entity> get_nearby(const EntitySystem& entitySystem, Entity entity) const;
    
    void update_position(Entity entity, float old_x, float old_y, float x, float y);

    // Whether a step from (old_x, old_y) to (x, y) keeps the entity in the
    // grid cell it is already listed in: then nobody's view changes.
    bool stays_in_cell(Entity entity, float old_x, float old_y, float x, float y) const;
    
  private:
    using key_t = std::tuple<uint16_t, uint16_t>;
    
    std::unordered_map<key_t, std::unordered_set<Entity>, Core::tuple_hash> grid;
};
