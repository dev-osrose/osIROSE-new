#include "entity_system.h"

#include "chat/whisper_chat.h"
#include "components/basic_info.h"
#include "components/client.h"
#include "components/gm_asks.h"
#include "components/life.h"
#include "components/muted.h"
#include "components/position.h"
#include "call.h"
#include "gm/commands.h"
#include "outbox.h"

#include <spdlog/fmt/fmt.h>

#include <algorithm>
#include <chrono>

// A GM's request to a player on this map or another (ISC_GM through the char
// server, which finds the player's map), and the answer back.
namespace Gm {
namespace {
using RoseCommon::Packet::IscGm;

// How long a GM waits for another map's answer.
constexpr auto answer_wait = std::chrono::seconds(5);

// Does `request` to `target`, a player on this map; the answer for the GM.
IscGm act(EntitySystem& es, Entity target, const IscGm& request) {
  auto& registry = es.registry();
  const auto& name = registry.get<Component::BasicInfo>(target).name;
  auto answer = IscGm::create(IscGm::ANSWER, name, 0, 0, 0, 0, 0, "");
  // A GM may go to anyone; nothing else reaches one above the GM.
  const auto* client = registry.try_get<Component::Client>(target);
  if (request.get_action() != IscGm::GOTO && client && client->access_level > request.get_gmLevel()) {
    answer.set_text(name + " is above your level");
    return answer;
  }
  switch (request.get_action()) {
    case IscGm::KICK:
      registry.ctx<Outbox>().close(target);
      answer.set_text("Kicked " + name);
      break;
    case IscGm::MUTE:
      registry.emplace_or_replace<Component::Muted>(
          target, std::chrono::system_clock::now() + std::chrono::minutes(request.get_minutes()));
      es.save_character(target);
      answer.set_text(fmt::format("Muted {} for {} min", name, request.get_minutes()));
      break;
    case IscGm::UNMUTE:
      registry.remove<Component::Muted>(target);
      es.save_character(target);
      answer.set_text("Unmuted " + name);
      break;
    case IscGm::SUMMON:
      if (registry.get<Component::Life>(target).hp <= 0) {
        answer.set_text(name + " is dead");
        break;
      }
      es.teleport_entity(target, request.get_x(), request.get_y(), request.get_map());
      answer.set_text("Summoned " + name);
      break;
    case IscGm::GOTO: {
      const auto& pos = registry.get<Component::Position>(target);
      answer.set_map(pos.map).set_x(pos.x).set_y(pos.y).set_text(fmt::format("Went to {} on map {}", name, pos.map));
      break;
    }
    case IscGm::ANSWER:
      break;
  }
  return answer;
}

// The GM takes `answer`: to the place it names (a /goto's), and its text.
std::string arrive(EntitySystem& es, Entity gm, const IscGm& answer) {
  if (answer.get_map() != 0) es.teleport_entity(gm, answer.get_x(), answer.get_y(), answer.get_map());
  return answer.get_text();
}

// Whether `gm` waits for an answer from `name`; the wait ends.
bool answered(Registry& registry, Entity gm, const std::string& name) {
  auto* asks = registry.try_get<Component::GmAsks>(gm);
  if (!asks) return false;
  const auto it = std::find(asks->names.begin(), asks->names.end(), name);
  if (it == asks->names.end()) return false;
  asks->names.erase(it);
  return true;
}
}  // namespace

std::string ask(Call& call, const std::string& name, IscGm request) {
  auto& registry = call.es.registry();
  request.set_gm(registry.get<Component::BasicInfo>(call.gm).name).set_gmLevel(call.level);
  const auto target = call.es.get_entity_from_name(name);
  if (target != entt::null && registry.all_of<Component::Client>(target)) {
    return arrive(call.es, call.gm, act(call.es, target, request));
  }
  registry.get_or_emplace<Component::GmAsks>(call.gm).names.push_back(name);
  registry.ctx<Outbox>().send_to_character(name, std::move(request));
  call.es.add_timer(answer_wait, [gm = call.gm, name](EntitySystem& es) { no_answer(es, gm, name); });
  return "Looking for " + name + " on the other maps";
}

void isc(EntitySystem& entitySystem, Entity entity, const IscGm& packet) {
  auto& registry = entitySystem.registry();
  if (packet.get_action() == IscGm::ANSWER) {
    if (answered(registry, entity, packet.get_gm())) {
      Chat::send_whisper(entitySystem, entity, arrive(entitySystem, entity, packet));
    }
    return;
  }
  if (!registry.all_of<Component::Client>(entity)) return;
  registry.ctx<Outbox>().send_to_character(packet.get_gm(), act(entitySystem, entity, packet));
}

void no_answer(EntitySystem& entitySystem, Entity gm, const std::string& name) {
  auto& registry = entitySystem.registry();
  if (!registry.valid(gm) || !answered(registry, gm, name)) return;
  Chat::send_whisper(entitySystem, gm, name + " is not online, or no map answered");
}

}  // namespace Gm
