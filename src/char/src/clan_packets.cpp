#include "clan_packets.h"

#include "srv_clan_icon_reply.h"
#include "srv_clan_icon_timestamp.h"

#include <chrono>

namespace Clans::Packets {
using Result = SrvClanCommand::ClanResult;

namespace {
// An online member's channel; offline is 0xFF.
constexpr uint8_t channel = 1, offline_channel = 0xFF;
}  // namespace

std::shared_ptr<SrvClanCommand> result(Result result) {
  return std::make_shared<SrvClanCommand>(SrvClanCommand::create(result));
}

std::shared_ptr<SrvClanCommand> mine(Result kind, const Clan& clan, const Member& member) {
  SrvClanCommand::ClanId id{};
  id.set_id(clan.id).set_mark_back(clan.mark_back).set_mark_center(clan.mark_center).set_level(clan.level);
  id.set_rank(static_cast<SrvClanCommand::ClanRank>(member.rank));
  SrvClanCommand::MyClan mine{};  // {}: the generated types are not zeroed otherwise
  mine.set_id(id).set_score(clan.score).set_rate(0).set_money(clan.money);
  mine.set_member_count(static_cast<int16_t>(clan.members.size())).set_contribution(member.contribution);
  for (size_t i = 0; i < clan.skills.size() && i < skill_slots; ++i) {
    SrvClanCommand::ClanSkill skill{};
    skill.set_id(clan.skills[i].id).set_expires(clan.skills[i].expires);
    mine.set_skills(skill, i);
  }
  auto p = result(kind);
  if (kind == Result::INFO) return p->set_clan(mine), p;
  p->set_clan(mine).set_name(clan.name).set_slogan(clan.slogan).set_motd(clan.notice);
  return p;
}

SrvClanCommand::ClanMember row(const Member& member, bool online) {
  SrvClanCommand::ClanMember r{};
  r.set_rank(static_cast<SrvClanCommand::ClanRank>(member.rank)).set_channel(online ? channel : offline_channel);
  r.set_contribution(member.contribution).set_level(member.level).set_job(member.job).set_name(member.name);
  return r;
}

std::shared_ptr<SrvClanCommand> named(Result kind, const std::string& name) {
  auto p = result(kind);
  switch (kind) {
    case Result::INVITED: p->set_inviter(name); break;
    case Result::REFUSED: p->set_refuser(name); break;
    case Result::QUIT: p->set_member(name); break;
    case Result::MOTD:
    case Result::SLOGAN: p->set_text(name); break;
    default: p->set_name(name); break;
  }
  return p;
}
std::shared_ptr<RoseCommon::CRosePacket> mark(ClanId clan, uint16_t crc, const std::vector<uint8_t>& data) {
  using RoseCommon::Packet::SrvClanIconReply;
  return std::make_shared<SrvClanIconReply>(SrvClanIconReply::create(clan, crc, data));
}

std::shared_ptr<RoseCommon::CRosePacket> mark_refused(Marking why) {
  // Id 0: the reason where the CRC goes.
  using RoseCommon::Packet::SrvClanIconReply;
  const auto error = why == Marking::TooSoon ? SrvClanIconReply::TOO_MANY_UPDATES : SrvClanIconReply::DB_ERROR;
  return std::make_shared<SrvClanIconReply>(SrvClanIconReply::create(0, error, {}));
}

std::shared_ptr<RoseCommon::CRosePacket> mark_time(std::optional<int64_t> at) {
  using RoseCommon::Packet::SrvClanIconTimestamp;
  if (!at) return std::make_shared<SrvClanIconTimestamp>(SrvClanIconTimestamp::create(0, 0, 0, 0, 0, 0));
  using namespace std::chrono;
  const sys_seconds t{seconds{*at}};
  const auto day = floor<days>(t);
  const year_month_day date{day};
  const hh_mm_ss time{t - day};
  return std::make_shared<SrvClanIconTimestamp>(SrvClanIconTimestamp::create(
      static_cast<uint16_t>(static_cast<int>(date.year())), static_cast<uint8_t>(static_cast<unsigned>(date.month())),
      static_cast<uint8_t>(static_cast<unsigned>(date.day())), static_cast<uint8_t>(time.hours().count()),
      static_cast<uint8_t>(time.minutes().count()), static_cast<uint8_t>(time.seconds().count())));
}

RoseCommon::Packet::IscClan shown(const Shown& shown) {
  using RoseCommon::Packet::IscClan;
  IscClan::MyClan clan{};
  if (const auto& tag = shown.tag) {
    IscClan::ClanId id{};
    id.set_id(tag->id).set_mark_back(tag->mark_back).set_mark_center(tag->mark_center).set_level(tag->level);
    id.set_rank(static_cast<IscClan::ClanRank>(tag->rank));
    clan.set_id(id).set_score(tag->score).set_money(tag->money).set_member_count(tag->members);
    clan.set_contribution(tag->contribution);
    for (size_t i = 0; i < tag->skills.size() && i < skill_slots; ++i) {
      IscClan::ClanSkill skill{};
      skill.set_id(tag->skills[i].id).set_expires(tag->skills[i].expires);
      clan.set_skills(skill, i);
    }
  }
  auto told = IscClan::create(clan, shown.tag ? shown.tag->name : std::string{});
  told.set_refund(shown.refund ? 1 : 0);
  return told;
}

Change change(const RoseCommon::Packet::IscClanAdjust& packet) {
  using RoseCommon::Packet::IscClanAdjust;
  // The packet's enumerations are in the core's order.
  static_assert(IscClanAdjust::SKILL_REMOVE == static_cast<int>(Change::Kind::SkillRemove));
  static_assert(IscClanAdjust::SUB == static_cast<int>(Op::Sub));
  return {.kind = static_cast<Change::Kind>(packet.get_change()), .op = static_cast<Op>(packet.get_op()),
          .value = packet.get_value(), .skill = packet.get_skill(), .expires = packet.get_expires()};
}

}  // namespace Clans::Packets
