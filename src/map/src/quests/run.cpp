#include "quests/engine.h"

#include "entity_system.h"
#include "logconsole.h"

#include <algorithm>

namespace QuestEngine {
namespace {
// A chain of next triggers cannot loop for ever.
constexpr int max_steps = 64;
// A random condition's roll: rand() % 101.
constexpr int32_t roll_range = 101;

// What can hold or be given with no player (a townsperson's trigger).
bool alone_ok(const QuestData::AnyCondition& c) {
  using namespace QuestData::Condition;
  if (const auto* other = std::get_if<Other>(&c)) return other->kind == 16 || other->kind == 22;
  return std::holds_alternative<WorldTime>(c) || std::holds_alternative<Random>(c) ||
         std::holds_alternative<ObjectVariable>(c) || std::holds_alternative<Event>(c) ||
         std::holds_alternative<SelectNpc>(c) || std::holds_alternative<NpcVariables>(c) ||
         std::holds_alternative<TimeOfDay>(c);
}
bool alone_ok(const QuestData::AnyReward& r) {
  using namespace QuestData::Reward;
  if (const auto* spawn = std::get_if<Spawn>(&r)) return spawn->who != 0;
  return std::holds_alternative<NextTrigger>(r) || std::holds_alternative<ObjectVariable>(r) ||
         std::holds_alternative<Message>(r) || std::holds_alternative<Delayed>(r) ||
         std::holds_alternative<ZoneTrigger>(r) || std::holds_alternative<ShowNpc>(r);
}

bool has_random(const QuestData::Trigger& trigger) {
  return std::ranges::any_of(trigger.conditions, [](const auto& c) {
    return std::holds_alternative<QuestData::Condition::Random>(c);
  });
}
}  // namespace

Ran run(EntitySystem& es, Entity entity, uint32_t hash, const Context& ctx) {
  const auto& db = es.game_data().quests;
  Ran ran;
  Selection sel;
  auto at = db.find(hash);
  // A trigger of an NPC's death runs only right after that death.
  if (at) {
    const auto& owners = db.owners(*at);
    if (!owners.empty() && !(ctx.event_npc && std::ranges::contains(owners, *ctx.event_npc))) return ran;
  }
  for (int steps = 0; at; ++steps) {
    if (steps == max_steps) {
      if (auto log = Core::CLog::GetLogger(Core::log_type::GENERAL).lock()) {
        log->warn("Quest trigger {} leads to a chain that does not end", hash);
      }
      break;
    }
    const auto& trigger = db.at(*at);
    // One roll per trigger that has a random condition.
    // Roll gives 1 + RANDOM(n): rand() % 101 is one less.
    sel.roll = has_random(trigger) && ctx.roll ? std::optional<uint32_t>(ctx.roll(roll_range) - 1) : std::nullopt;
    const bool held = std::ranges::all_of(trigger.conditions, [&](const auto& c) {
      return (!ctx.alone || alone_ok(c)) && check(es.registry(), entity, ctx, sel, c);
    });
    if (held && std::ranges::all_of(trigger.rewards, [&](const auto& r) {
          return (!ctx.alone || alone_ok(r)) && give(es, entity, ctx, sel, r, ran.teleport);
        })) {
      // The first to run is the one the reply names; what reward 009 runs
      // next the client follows itself.
      if (ran.outcome == Outcome::Invalid) {
        ran.outcome = Outcome::Success;
        ran.hash = trigger.hash;
      }
      if (!sel.next) return ran;
      at = db.find(*sel.next);
      sel = {};
      continue;
    }
    if (!trigger.check_next) break;
    at = db.next(*at);
  }
  if (ran.outcome == Outcome::Invalid && sel.server_only) ran.outcome = Outcome::Failed;
  return ran;
}
}  // namespace QuestEngine
