#include "quests/vars.h"

namespace QuestVars {
namespace {
// The kinds of variable, the high byte of the type.
constexpr uint16_t quest_var = 0;
constexpr uint16_t quest_switch = 1;
constexpr uint16_t quest_time = 2;
constexpr uint16_t episode = 3;
constexpr uint16_t job = 4;
constexpr uint16_t planet = 5;
constexpr uint16_t union_var = 6;
constexpr uint16_t quest_switches = 32;

template <size_t N>
int64_t at(const std::array<int16_t, N>& list, uint16_t n) {
  return n < N ? list[n] : 0;
}

template <size_t N>
void put(std::array<int16_t, N>& list, uint16_t n, int64_t value) {
  if (n < N) list[n] = static_cast<int16_t>(value);
}

Component::Quest* selected(Component::Quests& q, std::optional<uint8_t> slot) {
  if (!slot || *slot >= q.quests.size() || q.quests[*slot].id == 0) return nullptr;
  return &q.quests[*slot];
}
}  // namespace

bool compare(uint8_t op, int64_t actual, int64_t wanted) {
  switch (op) {
    case 0:
      return actual == wanted;
    case 1:
      return actual > wanted;
    case 2:
      return actual >= wanted;
    case 3:
      return actual < wanted;
    case 4:
      return actual <= wanted;
    case 10:
      return actual != wanted;
    default:
      return false;
  }
}

int64_t apply(uint8_t op, int64_t current, int64_t value) {
  switch (op) {
    case 5:
      return value;
    case 6:
      return current + value;
    case 7:
      return current - value;
    case 8:
      return 0;
    case 9:
      return 1;
    default:
      return current;
  }
}

uint32_t time_left(uint32_t expires, uint32_t world_time) { return expires > world_time ? expires - world_time : 0; }

std::optional<int64_t> get(const Component::Quests& q, std::optional<uint8_t> slot, uint16_t type, uint16_t n,
                           uint32_t world_time) {
  switch (type >> 8) {
    case quest_var:
    case quest_switch:
    case quest_time: {
      if (!slot || *slot >= q.quests.size() || q.quests[*slot].id == 0) return std::nullopt;
      const auto& quest = q.quests[*slot];
      if (type >> 8 == quest_var) return at(quest.vars, n);
      if (type >> 8 == quest_switch) return n < quest_switches && (quest.switches & (1u << n)) != 0;
      return time_left(quest.expires, world_time);
    }
    case episode:
      return at(q.episodes, n);
    case job:
      return at(q.jobs, n);
    case planet:
      return at(q.planets, n);
    case union_var:
      return at(q.unions, n);
    default:
      return 0;
  }
}

bool set(Component::Quests& q, std::optional<uint8_t> slot, uint16_t type, uint16_t n, int64_t value) {
  switch (type >> 8) {
    case quest_var:
    case quest_switch:
    case quest_time: {
      auto* quest = selected(q, slot);
      if (!quest) return false;
      if (type >> 8 == quest_var) put(quest->vars, n, value);
      if (type >> 8 == quest_switch && n < quest_switches) {
        quest->switches = value != 0 ? quest->switches | (1u << n) : quest->switches & ~(1u << n);
      }
      return true;
    }
    case episode:
      put(q.episodes, n, value);
      return true;
    case job:
      put(q.jobs, n, value);
      return true;
    case planet:
      put(q.planets, n, value);
      return true;
    case union_var:
      put(q.unions, n, value);
      return true;
    default:
      return true;
  }
}
}  // namespace QuestVars
