#include "map/clan.h"

#include "clan_rules.h"
#include "components/basic_info.h"
#include "components/guild.h"
#include "components/inventory.h"
#include "components/level.h"
#include "outbox.h"
#include "srv_clan_command.h"
#include "srv_set_money.h"
#include "utils/transfer_to_char_server.h"

#include <tuple>

using namespace RoseCommon::Packet;

void Clan::command(EntitySystem& es, Entity entity, const CliClanCommand& packet) {
  if (packet.get_command() != CliClanCommand::CREATE) return;
  auto& registry = es.registry();
  auto& guild = registry.get<Component::Guild>(entity);
  auto& inventory = registry.get<Component::Inventory>(entity);
  if (guild.id != 0 || guild.founding_fee != 0 || registry.get<Component::Level>(entity).level < ClanRules::found_level ||
      inventory.zuly < ClanRules::found_fee) {
    registry.ctx<Outbox>().send(Outbox::To::Entity, entity, SrvClanCommand::create(SrvClanCommand::MISSING_CONDITION));
    return;
  }
  inventory.zuly -= ClanRules::found_fee;
  guild.founding_fee = ClanRules::found_fee;
  registry.ctx<Outbox>().send(Outbox::To::Entity, entity, SrvSetMoney::create(inventory.zuly));
  Utils::transfer_to_char_server(es, entity, packet);
}

void Clan::isc_clan(EntitySystem& es, Entity entity, const IscClan& packet) {
  auto& registry = es.registry();
  auto& outbox = registry.ctx<Outbox>();
  auto& guild = registry.get<Component::Guild>(entity);
  if (packet.get_refund() != 0) {
    if (guild.founding_fee == 0) return;
    auto& inventory = registry.get<Component::Inventory>(entity);
    inventory.zuly += guild.founding_fee;
    guild.founding_fee = 0;
    outbox.send(Outbox::To::Entity, entity, SrvSetMoney::create(inventory.zuly));
    return;
  }
  const auto clan = packet.get_clan();
  const auto id = clan.get_id();
  const auto looks = std::tuple{guild.id, guild.rank, guild.level, guild.mark_back, guild.mark_center, guild.name};
  guild.founding_fee = 0;
  guild.id = id.get_id();
  guild.rank = static_cast<uint8_t>(id.get_rank());
  guild.level = id.get_level();
  guild.mark_back = id.get_mark_back();
  guild.mark_center = id.get_mark_center();
  guild.name = packet.get_name();
  guild.score = clan.get_score();
  guild.money = clan.get_money();
  guild.members = clan.get_member_count();
  guild.contribution = clan.get_contribution();
  guild.skills.clear();
  for (const auto& skill : clan.get_skills()) {
    if (skill.get_id() != 0) guild.skills.push_back({skill.get_id(), skill.get_expires()});
  }
  // Only what others see is shown again.
  if (looks == std::tuple{guild.id, guild.rank, guild.level, guild.mark_back, guild.mark_center, guild.name}) return;

  SrvClanCommand::ClanId shown{};
  shown.set_id(guild.id).set_mark_back(guild.mark_back).set_mark_center(guild.mark_center).set_level(guild.level);
  shown.set_rank(static_cast<SrvClanCommand::ClanRank>(guild.rank));
  auto set = SrvClanCommand::create(SrvClanCommand::SET);
  set.set_object_id(registry.get<Component::BasicInfo>(entity).id).set_clan_id(shown).set_name(guild.name);
  outbox.send(Outbox::To::Nearby, entity, std::move(set));
}

std::vector<SrvPlayerChar::ClanTag> Clan::tag(const Registry& registry, Entity entity) {
  const auto& guild = registry.get<Component::Guild>(entity);
  if (guild.id == 0) return {};
  SrvPlayerChar::ClanId id{};
  id.set_id(guild.id).set_mark_back(guild.mark_back).set_mark_center(guild.mark_center).set_level(guild.level);
  id.set_rank(static_cast<SrvPlayerChar::ClanRank>(guild.rank));
  SrvPlayerChar::ClanTag tag{};
  tag.set_clan(id).set_name(guild.name);
  return {tag};
}
