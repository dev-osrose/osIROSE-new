#include "friends_db.h"

#include "connection.h"

namespace FriendsDb {

std::vector<Messenger::Friend> load(sqlpp::mysql::connection& db, Messenger::CharId who) {
  const Core::FriendsTable mine{};
  const Core::CharacterTable characters{};
  std::vector<Messenger::Friend> friends;
  for (const auto& row : db(sqlpp::select(mine.friendId, characters.name)
                                .from(mine.join(characters).on(characters.id == mine.friendId))
                                .where(mine.charId == who))) {
    friends.push_back({static_cast<Messenger::CharId>(row.friendId), std::string{row.name}, false});
  }
  // Those that list `who` back.
  for (const auto& row : db(sqlpp::select(mine.charId).from(mine).where(mine.friendId == who))) {
    for (auto& f : friends) {
      if (f.id == row.charId) f.lists_me = true;
    }
  }
  return friends;
}

void apply(sqlpp::mysql::connection& db, const Messenger::Effect& effect) {
  const Core::FriendsTable friends{};
  using Kind = Messenger::Effect::Kind;
  switch (effect.kind) {
    case Kind::AddPair:
      for (const auto& [a, b] : {std::pair{effect.a, effect.b}, std::pair{effect.b, effect.a}}) {
        const bool listed = !db(sqlpp::select(friends.charId).from(friends).where(friends.charId == a and
                                                                                  friends.friendId == b))
                                 .empty();
        if (!listed) db(sqlpp::insert_into(friends).set(friends.charId = a, friends.friendId = b));
      }
      return;
    case Kind::Remove:
      db(sqlpp::delete_from(friends).where(friends.charId == effect.a and friends.friendId == effect.b));
      return;
    case Kind::Load:
      return;  // the caller's: it reads the list
  }
}

}  // namespace FriendsDb
