#include "clans_db.h"

#include "connection.h"

namespace ClansDb {
using namespace Clans;

namespace {
void set_clan(sqlpp::mysql::connection& db, CharId who, ClanId clan, uint8_t rank) {
  const ::Core::CharacterTable characters{};
  db(sqlpp::update(characters)
         .set(characters.clanid = clan, characters.clanRank = rank, characters.clanContribution = 0)
         .where(characters.id == who));
}

std::optional<Clan> load_clan(sqlpp::mysql::connection& db, ClanId id) {
  const ::Core::ClanTable clans{};
  const auto found = db(sqlpp::select(clans.id, clans.name, clans.slogan, clans.news, clans.grade, clans.cp,
                                      clans.money, clans.back, clans.logo, clans.markAt)
                            .from(clans)
                            .where(clans.id == static_cast<int32_t>(id)));
  if (found.empty()) return std::nullopt;
  const auto& row = found.front();
  Clan clan;
  clan.id = id;
  clan.name = std::string{row.name.value_or("")};
  clan.slogan = std::string{row.slogan.value_or("")};
  clan.notice = std::string{row.news.value_or("")};
  clan.level = static_cast<uint8_t>(row.grade.value_or(1));
  clan.score = static_cast<int32_t>(row.cp.value_or(0));
  clan.money = row.money;
  clan.mark_back = static_cast<uint16_t>(row.back.value_or(0));
  clan.mark_center = static_cast<uint16_t>(row.logo.value_or(0));
  if (row.markAt) clan.mark_at = static_cast<int64_t>(*row.markAt);
  const ::Core::ClanSkillTable skills{};
  for (const auto& s : db(sqlpp::select(skills.skill, skills.expires)
                              .from(skills)
                              .where(skills.clanId == static_cast<int32_t>(id))
                              .order_by(skills.slot.asc()))) {
    clan.skills.push_back({static_cast<int16_t>(s.skill), static_cast<uint32_t>(s.expires)});
  }
  const ::Core::CharacterTable characters{};
  for (const auto& m : db(sqlpp::select(characters.id, characters.name, characters.clanRank,
                                        characters.clanContribution, characters.level, characters.job)
                              .from(characters)
                              .where(characters.clanid == id)
                              .order_by(characters.id.asc()))) {
    clan.members.push_back({static_cast<CharId>(m.id), std::string{m.name}, static_cast<uint8_t>(m.clanRank),
                            static_cast<int32_t>(m.clanContribution), static_cast<int16_t>(m.level),
                            static_cast<int16_t>(m.job.value_or(0))});
  }
  return clan;
}
}  // namespace

std::optional<Clan> load(sqlpp::mysql::connection& db, CharId who) {
  const ::Core::CharacterTable characters{};
  const auto found = db(sqlpp::select(characters.clanid).from(characters).where(characters.id == who));
  if (found.empty() || found.front().clanid == 0) return std::nullopt;
  return load_clan(db, static_cast<ClanId>(found.front().clanid));
}

std::optional<Clan> found(sqlpp::mysql::connection& db, const Effect& found) {
  const ::Core::ClanTable clans{};
  if (!db(sqlpp::select(clans.id).from(clans).where(clans.name == found.name)).empty()) return std::nullopt;
  const auto id = db(sqlpp::insert_into(clans).set(clans.name = found.name, clans.slogan = found.slogan.value_or(""),
                                                   clans.back = found.mark_back, clans.logo = found.mark_center,
                                                   clans.grade = 1, clans.cp = 0, clans.money = 0))
                      .last_insert_id;
  set_clan(db, found.who, static_cast<ClanId>(id), Rank::master);
  return load_clan(db, static_cast<ClanId>(id));
}

void apply(sqlpp::mysql::connection& db, const Effect& effect) {
  const ::Core::CharacterTable characters{};
  const ::Core::ClanTable clans{};
  using Kind = Effect::Kind;
  switch (effect.kind) {
    case Kind::Join: return set_clan(db, effect.who, effect.clan, effect.rank);
    case Kind::Leave: return set_clan(db, effect.who, 0, 0);
    case Kind::SetRank:
      db(sqlpp::update(characters).set(characters.clanRank = effect.rank).where(characters.id == effect.who));
      return;
    case Kind::Texts:
      if (effect.slogan) {
        db(sqlpp::update(clans).set(clans.slogan = *effect.slogan).where(clans.id == static_cast<int32_t>(effect.clan)));
      }
      if (effect.notice) {
        db(sqlpp::update(clans).set(clans.news = *effect.notice).where(clans.id == static_cast<int32_t>(effect.clan)));
      }
      return;
    case Kind::Disband:
      db(sqlpp::update(characters)
             .set(characters.clanid = 0, characters.clanRank = 0, characters.clanContribution = 0)
             .where(characters.clanid == effect.clan));
      db(sqlpp::delete_from(clans).where(clans.id == static_cast<int32_t>(effect.clan)));
      return;
    case Kind::Vars: {
      const auto clan = static_cast<int32_t>(effect.clan);
      auto transaction = sqlpp::start_transaction(db);
      db(sqlpp::update(clans)
             .set(clans.grade = effect.level, clans.cp = effect.score, clans.money = effect.money)
             .where(clans.id == clan));
      const ::Core::ClanSkillTable skills{};
      db(sqlpp::delete_from(skills).where(skills.clanId == clan));
      for (size_t slot = 0; slot < effect.skills.size(); ++slot) {
        db(sqlpp::insert_into(skills).set(skills.clanId = clan, skills.slot = slot, skills.skill = effect.skills[slot].id,
                                          skills.expires = effect.skills[slot].expires));
      }
      transaction.commit();
      return;
    }
    case Kind::Contribution:
      db(sqlpp::update(characters)
             .set(characters.clanContribution = effect.contribution)
             .where(characters.id == effect.who));
      return;
    case Kind::Load:
    case Kind::Found:
    case Kind::Mark:
    case Kind::MarkFor: return;  // the caller's: they read
  }
}

Marking set_mark(sqlpp::mysql::connection& db, const Effect& mark, int64_t now) {
  const ::Core::ClanTable clans{};
  const auto clan = clans.id == static_cast<int32_t>(mark.clan);
  // One statement: two uploads at once cannot both pass the cooldown.
  const auto set = db(sqlpp::update(clans)
                          .set(clans.back = 0, clans.logo = mark.mark_center, clans.mark = mark.data, clans.markAt = now)
                          .where(clan and (clans.markAt.is_null() or clans.markAt <= now - mark_cooldown.count())));
  if (set.affected_rows > 0) return Marking::Set;
  return db(sqlpp::select(clans.id).from(clans).where(clan)).empty() ? Marking::Failed : Marking::TooSoon;
}

std::optional<std::vector<uint8_t>> mark_of(sqlpp::mysql::connection& db, ClanId clan) {
  const ::Core::ClanTable clans{};
  const auto found = db(sqlpp::select(clans.mark)
                            .from(clans)
                            .where(clans.id == static_cast<int32_t>(clan) and clans.back == 0 and clans.mark.is_not_null()));
  if (found.empty() || !found.front().mark) return std::nullopt;
  const auto& mark = *found.front().mark;
  return std::vector<uint8_t>(mark.begin(), mark.end());
}

}  // namespace ClansDb
