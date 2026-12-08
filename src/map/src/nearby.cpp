#include "nearby.h"
#include "entity_system.h"

#include <algorithm>
#include <limits>
#include <set>

namespace {
constexpr float cell_size = 1000.f;  // cm: 10 m
constexpr int view_cells = 10;      // cells seen each way

// A 10 m cell; a coordinate off the grid (negative, huge or NaN, as a
// client may send) counts as its nearest edge.
uint16_t grid_cell(float coordinate) {
    constexpr float last_cell = std::numeric_limits<uint16_t>::max();
    const float cell = coordinate / cell_size;
    return static_cast<uint16_t>(cell >= 0.f ? std::min(cell, last_cell) : 0.f);
}

std::tuple<uint16_t, uint16_t> get_grid_position(float x, float y) {
    return {grid_cell(x), grid_cell(y)};
}

std::tuple<uint16_t, uint16_t> get_grid_position(const Component::Position& pos) {
    return get_grid_position(pos.x, pos.y);
}

std::tuple<uint16_t, uint16_t> get_grid_position(const EntitySystem& entitySystem, Entity e) {
    const auto* pos = entitySystem.try_get_component<Component::Position>(e);
    if (!pos) return {0, 0};
    return get_grid_position(pos->x, pos->y);
}
}

void Nearby::add_entity(Registry& registry, Entity entity) {
  if (entity == entt::null || !registry.valid(entity)) return;
  if (const auto* pos = registry.try_get<Component::Position>(entity)) {
    grid[get_grid_position(*pos)].insert(entity);
  }
}

void Nearby::remove_entity(Registry& registry, Entity entity) {
  if (entity == entt::null || !registry.valid(entity)) return;
  if (const auto* pos = registry.try_get<Component::Position>(entity)) {
      auto& list = grid[get_grid_position(*pos)];
      list.erase(entity);
  }
}
    
bool Nearby::is_listed(const Registry& registry, Entity entity) const {
  const auto* pos = registry.try_get<Component::Position>(entity);
  if (!pos) return false;
  const auto it = grid.find(get_grid_position(*pos));
  return it != grid.cend() && it->second.count(entity);
}

bool Nearby::is_nearby(const EntitySystem& entitySystem, Entity first, Entity second) const {
  if (first == entt::null || second == entt::null) return false;
    auto pos_first = get_grid_position(entitySystem, first);
    auto pos_second = get_grid_position(entitySystem, second);
    if (std::abs(std::get<0>(pos_first) - std::get<0>(pos_second)) <= view_cells
        && std::abs(std::get<1>(pos_first) - std::get<1>(pos_second)) <= view_cells)
        return true;
    return false;
}
    
std::vector<Entity> Nearby::get_nearby(const EntitySystem& entitySystem, Entity entity) const {
  std::set<Entity> tmp, result;
  auto pos = get_grid_position(entitySystem, entity);
  // int, not uint16_t: next to the last cell a uint16_t counter wrapped and
  // the loop never ended.
  constexpr int cells = std::numeric_limits<uint16_t>::max() + 1;
  // Up to view_cells each way, as is_nearby: one short on the far side, the
  // view was not mutual.
  for (int x = std::max(0, std::get<0>(pos) - view_cells); x <= std::min(cells - 1, std::get<0>(pos) + view_cells); ++x) {
      for (int y = std::max(0, std::get<1>(pos) - view_cells); y <= std::min(cells - 1, std::get<1>(pos) + view_cells); ++y) {
          if (const auto it = grid.find({static_cast<uint16_t>(x), static_cast<uint16_t>(y)}); it != grid.cend()) {
              tmp.insert(it->second.cbegin(), it->second.cend());
          }
      }
  }

  for (auto en : tmp) {
    if (entitySystem.is_valid(en)) {
      result.insert(en);
    } else {
      //TODO: Remove invalid entity from the list
    }
  }
  result.erase(entity);
  return {result.cbegin(), result.cend()};
}
    
bool Nearby::stays_in_cell(Entity entity, float old_x, float old_y, float x, float y) const {
  const auto cell = get_grid_position(x, y);
  if (cell != get_grid_position(old_x, old_y)) return false;
  const auto it = grid.find(cell);
  return it != grid.cend() && it->second.count(entity);
}

void Nearby::update_position(Entity entity, float old_x, float old_y, float x, float y) {
  if (old_x && old_y) {
    auto &list = grid[get_grid_position(old_x, old_y)];
    list.erase(entity);
  }
  grid[get_grid_position(x, y)].insert(entity);
}
