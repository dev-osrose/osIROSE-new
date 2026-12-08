#include "character_db.h"

#include "clans.h"
#include "connection.h"

#include <array>

namespace {
// What the original's create_char gave every new character.
struct StartItem {
  uint32_t type, id, slot;
};
constexpr uint32_t hat_type = 2, hat_slot = 12, hat_for_race_0 = 222, hat_for_other_races = 221;
constexpr std::array<StartItem, 2> start_items{{{3, 30, 3}, {8, 1, 7}}};
constexpr uint32_t start_durability = 45;
// Full stamina: the original's tagGrowAbility::Init set MAX_STAMINA.
constexpr uint32_t start_stamina = 5000;
constexpr std::array<uint16_t, 15> start_skills{11, 12, 16, 19, 20, 21, 26, 41, 42, 43, 46, 47, 48, 49, 50};

// Whether the row is a clan's master.
auto is_master(const Core::CharacterTable& characters) {
  return characters.clanid != 0 and characters.clanRank == Clans::Rank::master;
}
}  // namespace

bool CharacterDb::create(sqlpp::mysql::connection& db, uint32_t account, const std::string& name, uint8_t race,
                         uint8_t face, uint8_t hair, uint8_t stone, std::optional<StartingStats> stats,
                         std::optional<Spot> start) {
  const Core::CharacterTable characters{};
  const Core::InventoryTable inventory{};
  const Core::SkillTable skills{};
  if (!db(sqlpp::select(characters.id).from(characters).where(characters.name == name)).empty()) return false;

  auto transaction = sqlpp::start_transaction(db);
  const auto id = db(sqlpp::insert_into(characters).set(
                         characters.userid = account, characters.name = name, characters.race = race,
                         characters.face = face, characters.hair = hair, characters.stone = stone,
                         characters.reviveMap = first_revive.map, characters.reviveX = first_revive.x,
                         characters.reviveY = first_revive.y, characters.stamina = start_stamina))
                      .last_insert_id;
  if (stats) {
    db(sqlpp::update(characters)
           .set(characters.str = stats->str, characters.dex = stats->dex, characters.int_ = stats->int_,
                characters.con = stats->con, characters.charm = stats->charm, characters.sense = stats->sense,
                characters.zuly = stats->zuly)
           .where(characters.id == id));
  }
  if (start) {
    db(sqlpp::update(characters)
           .set(characters.map = start->map, characters.x = static_cast<int64_t>(start->x),
                characters.y = static_cast<int64_t>(start->y))
           .where(characters.id == id));
  }
  const auto add_item = [&](uint32_t type, uint32_t item, uint32_t slot) {
    db(sqlpp::insert_into(inventory).set(inventory.charId = id, inventory.itemtype = type, inventory.itemid = item,
                                         inventory.amount = 1, inventory.slot = slot,
                                         inventory.durability = start_durability));
  };
  for (const auto& item : start_items) add_item(item.type, item.id, item.slot);
  add_item(hat_type, race == 0 ? hat_for_race_0 : hat_for_other_races, hat_slot);
  for (const auto skill : start_skills) {
    db(sqlpp::insert_into(skills).set(skills.charId = id, skills.id = skill, skills.level = 1));
  }
  transaction.commit();
  return true;
}

bool CharacterDb::set_delete_time(sqlpp::mysql::connection& db, uint32_t account, const std::string& name,
                                  std::optional<std::chrono::seconds> delay) {
  const Core::CharacterTable characters{};
  const auto mine = characters.userid == account and characters.name == name;
  // A clan's master is not deleted (the original's ws_ClanCharGET check): it
  // hands the clan over or disbands it first.
  if (delay && !db(sqlpp::select(characters.id).from(characters).where(mine and is_master(characters))).empty()) {
    return false;
  }
  std::optional<std::chrono::system_clock::time_point> when;
  if (delay) when = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now() + *delay);
  db(sqlpp::update(characters).set(characters.deleteDate = when).where(mine));
  return true;
}

std::vector<uint32_t> CharacterDb::purge_due(sqlpp::mysql::connection& db, uint32_t account) {
  const Core::CharacterTable characters{};
  const Core::BankTable banks{};
  const Core::SessionTable sessions{};
  const Core::PartyTable parties{};
  const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
  const auto due = characters.deleteDate <= now and not is_master(characters);
  std::vector<uint32_t> found;
  for (const auto& row : db(sqlpp::select(characters.id).from(characters).where(characters.userid == account and due))) {
    found.push_back(row.id);
  }
  std::vector<uint32_t> purged;
  for (const auto id : found) {
    auto transaction = sqlpp::start_transaction(db);
    // What names it without a foreign key; the rest (bag, wishlist, skills,
    // hotbar, quests, friends both ways, memos to it, party membership)
    // goes with the row by ON DELETE CASCADE.
    db(sqlpp::update(banks).set(banks.holder = std::nullopt).where(banks.holder == id));
    db(sqlpp::update(sessions).set(sessions.charid = std::nullopt).where(sessions.charid == id));
    db(sqlpp::delete_from(parties).where(parties.leaderId == id));
    // Still due (not cancelled, nor made master, since).
    if (db(sqlpp::delete_from(characters).where(characters.id == id and due)).affected_rows == 1) {
      transaction.commit();
      purged.push_back(id);
    } else {
      transaction.rollback();
    }
  }
  return purged;
}

std::optional<uint32_t> CharacterDb::in_slot(const std::vector<uint32_t>& characters, uint8_t slot) {
  if (slot >= characters.size()) return std::nullopt;
  return characters[slot];
}
