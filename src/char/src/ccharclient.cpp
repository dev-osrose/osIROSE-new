// Copyright 2016 Chirstopher Torres (Raven), L3nn0x
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
// http ://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include "ccharclient.h"
#include "ccharisc.h"
#include "ccharserver.h"
#include "character_db.h"
#include "connection.h"
#include "account_auth.h"
#include "cli_clan_command.h"
#include "cli_join_server_token_req.h"
#include "connectionpool.h"
#include "config.h"
#include "dataconsts.h"
#include "srv_channel_list_reply.h"
#include "srv_char_list_reply.h"
#include "srv_create_char_reply.h"
#include "srv_delete_char_reply.h"
#include "srv_join_server_reply.h"
#include "srv_switch_server.h"

#include <random>

using namespace RoseCommon;

namespace {
constexpr size_t convertSlot(uint8_t slot) {
    using namespace Packet;
    switch (static_cast<RoseCommon::EquippedPosition>(slot)) {
        case RoseCommon::EquippedPosition::GOGGLES:
            return SrvCharListReply::GOOGLES;
        case RoseCommon::EquippedPosition::HELMET:
            return SrvCharListReply::HELMET;
        case RoseCommon::EquippedPosition::ARMOR:
            return SrvCharListReply::ARMOR;
        case RoseCommon::EquippedPosition::BACKPACK:
            return SrvCharListReply::BACKPACK;
        case RoseCommon::EquippedPosition::GAUNTLET:
            return SrvCharListReply::GAUNTLET;
        case RoseCommon::EquippedPosition::BOOTS:
            return SrvCharListReply::BOOTS;
        case RoseCommon::EquippedPosition::WEAPON_R:
            return SrvCharListReply::WEAPON_R;
        case RoseCommon::EquippedPosition::WEAPON_L:
            return SrvCharListReply::WEAPON_L;
        default:
            break;
    }
    return SrvCharListReply::WEAPON_R;
}
}

CCharClient::CCharClient()
    : CRoseClient(), accessRights_(0), loginState_(eSTATE::DEFAULT), sessionId_(0), userId_(0), channelId_(0), server_(nullptr) {}

CCharClient::CCharClient(CCharServer *server, std::unique_ptr<Core::INetwork> _sock)
    : CRoseClient(std::move(_sock)),
      accessRights_(0),
      loginState_(eSTATE::DEFAULT),
      sessionId_(0),
      userId_(0),
      channelId_(0),
      server_(server) {}

CCharClient::~CCharClient() {
    if (server_) server_->unload_user(charId_);
}

bool CCharClient::handlePacket(uint8_t *_buffer) {
  switch (CRosePacket::type(_buffer)) {
    case ePacketType::PAKCS_JOIN_SERVER_REQ: {
      const auto P = Packet::CliJoinServerReq::create(_buffer);
      return joinServer(P.get_sessionId(), P.get_password(), false);
    }
    case ePacketType::PAKCS_JOIN_SERVER_TOKEN_REQ: {
      const auto P = Packet::CliJoinServerTokenReq::create(_buffer);
      return joinServer(P.get_sessionId(), P.get_token(), true);
    }
    case ePacketType::PAKCS_CHAR_LIST_REQ:
      return sendCharListReply();
    case ePacketType::PAKCS_CREATE_CHAR_REQ:
      return sendCharCreateReply(Packet::CliCreateCharReq::create(_buffer));
    case ePacketType::PAKCS_DELETE_CHAR_REQ:
      return sendCharDeleteReply(Packet::CliDeleteCharReq::create(_buffer));
    case ePacketType::PAKCS_SELECT_CHAR_REQ:
      return sendCharSelectReply(Packet::CliSelectCharReq::create(_buffer));
    case ePacketType::PAKCS_CLAN_COMMAND:
      // A clan is founded through the map, which takes the fee.
      if (Packet::CliClanCommand::create(_buffer).get_command() == Packet::CliClanCommand::CREATE) return true;
      [[fallthrough]];
    case ePacketType::PAKCS_CLAN_CHAT:
    case ePacketType::PAKCS_CLAN_ICON_SET:
    case ePacketType::PAKCS_CLAN_ICON_REQ:
    case ePacketType::PAKCS_CLAN_ICON_TIMESTAMP:
    case ePacketType::PAKCS_CHATROOM:
    case ePacketType::PAKCS_CHATROOM_MESSAGE:
    case ePacketType::PAKCS_MEMO:
    case ePacketType::PAKCS_MESSENGER:
    case ePacketType::PAKCS_MESSENGER_CHAT:
      // Memos and the friends list, on this connection while the character plays.
      if (loginState_ != eSTATE::LOGGEDIN || charId_ == 0) return true;
      server_->dispatch_client(charId_, fetchPacket<false>(_buffer));
      return true;
    case ePacketType::PAKCS_ALIVE:
      if (loginState_ != eSTATE::LOGGEDIN) {
        logger_->warn("Client {} is attempting to execute an action before loggin in.", userId_);
        return true;
      }
      [[fallthrough]];
    default:
      CRoseClient::handlePacket(_buffer);
  }
  return true;
}

void CCharClient::tick() {
  // At character select the client sends nothing: the session lives as long
  // as this link, or the LoginServer's sweep drops it after 5 minutes.
  if (loginState_ != eSTATE::DEFAULT) updateSession();
}

void CCharClient::updateSession() {
  if (!session_refresh_.due(Core::Time::GetTickCount())) return;
  logger_->trace("CCharClient::updateSession()");
  auto conn = Core::connectionPool.getConnection<Core::Osirose>();
  Core::refresh_session(conn.get(), sessionId_);
}

bool CCharClient::joinServer(uint32_t sessionID, const std::string& secret, bool token) {
  logger_->trace("CCharClient::joinServer");

  if (loginState_ != eSTATE::DEFAULT) {
    logger_->warn("Client {} is attempting to login when already logged in.", get_id());
    return true;
  }

  auto conn = Core::connectionPool.getConnection<Core::Osirose>();
  Core::SessionTable sessions{};
  try {
    const bool authorised = token ? Core::session_token_ok(conn.get(), sessionID, secret)
                                  : Core::session_password_ok(conn.get(), sessionID, secret);
    if (!authorised) {
      logger_->debug("Client {} failed the session check.", get_id());
      send(Packet::SrvJoinServerReply::create(Packet::SrvJoinServerReply::INVALID_PASSWORD, 0));
      return true;
    }
    const auto res = conn(
        sqlpp::select(sessions.userid, sessions.channelid).from(sessions).where(sessions.id == sessionID));
    if (!res.empty()) {
      loginState_ = eSTATE::LOGGEDIN;
      const auto &row = res.front();
      userId_ = row.userid;
      channelId_ = row.channelid.value_or(0);

      sessionId_ = sessionID;
      
      logger_->debug("Client {} accepted with sessionid {}.", get_id(), sessionId_);
      auto packet = Packet::SrvJoinServerReply::create(Packet::SrvJoinServerReply::OK, std::time(nullptr));
      send(packet);
    } else {
      logger_->debug("Client {} failed the session check.", get_id());
      auto packet = Packet::SrvJoinServerReply::create(Packet::SrvJoinServerReply::INVALID_PASSWORD, 0);
      send(packet);
    }
  } catch (const sqlpp::exception &e) {
    logger_->error("Error while accessing the database: {}", e.what());
    auto packet = Packet::SrvJoinServerReply::create(Packet::SrvJoinServerReply::FAILED, 0);
    send(packet);
  }
  return true;
}

bool CCharClient::sendCharListReply() {
  logger_->trace("CCharClient::sendCharListReply");

  if (loginState_ == eSTATE::DEFAULT) {
    logger_->warn("Client {} is attempting to get the char list before logging in.", get_id());
    return true;
  }

  auto conn = Core::connectionPool.getConnection<Core::Osirose>();
  Core::CharacterTable table{};

  // Those whose delete time has passed go for good first (the original's
  // ws_CharDELETE at the character list).
  try {
    for (const auto id : CharacterDb::purge_due(conn.get(), userId_)) logger_->info("Character {} deleted for good", id);
  } catch (const sqlpp::exception& e) {
    logger_->error("Purging deleted characters failed: {}", e.what());
  }

  auto packet = Packet::SrvCharListReply::create();

  std::time_t now_c = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
  characterRealId_.clear();
  for (const auto &row : conn(sqlpp::select(sqlpp::all_of(table)).from(table).where(table.userid == userId_))) {
    Packet::SrvCharListReply::CharInfo charInfo;
    charInfo.set_name(std::string{row.name});
    charInfo.set_race(row.race);
    charInfo.set_level(row.level);
    charInfo.set_job(row.job.value_or(0));
    charInfo.set_face(row.face);
    charInfo.set_hair(row.hair);
    auto _remaining_time = 0;  // Get time in seconds until delete

    if(row.deleteDate.has_value())
      _remaining_time = std::difftime(std::chrono::system_clock::to_time_t(*row.deleteDate), now_c);
  
    charInfo.set_remainSecsUntilDelete(_remaining_time);
    characterRealId_.push_back(row.id);
    Core::InventoryTable inv{};
    for (const auto &iv : conn(sqlpp::select(inv.slot, inv.itemid).from(inv).where(inv.charId == row.id and inv.slot < 10))) {
        Packet::SrvCharListReply::EquippedItem item;
        item.set_id(iv.itemid);
        item.set_gem_opt(0);
        item.set_socket(0);
        item.set_grade(0);
        charInfo.set_items(item, convertSlot(iv.slot));
    }
    packet.add_characters(charInfo);
  }
  send(packet);

  return true;
}

bool CCharClient::sendCharCreateReply(RoseCommon::Packet::CliCreateCharReq&& P) {
  logger_->trace("CCharClient::sendCharCreateReply");

  if (loginState_ == eSTATE::DEFAULT) {
    logger_->warn("Client {} is attempting to get the create a char before logging in.", get_id());
    return true;
  }
  // Only what the create screen offers, under a name that shows as what it is.
  if (!CharacterDb::valid_name(P.get_name()) ||
      !CharacterDb::valid_looks(P.get_race(), P.get_face(), P.get_hair(), P.get_stone())) {
    send(Packet::SrvCreateCharReply::create(Packet::SrvCreateCharReply::INVALID_VALUE));
    return true;
  }
  auto conn = Core::connectionPool.getConnection<Core::Osirose>();
  auto res = Packet::SrvCreateCharReply::OK;
  try {
    // The Start Point picked on the create screen.
    const auto start = CharacterDb::beginner_spot(P.get_zone(), [](uint32_t n) {
      static thread_local std::mt19937 gen{std::random_device{}()};
      return std::uniform_int_distribution<uint32_t>{0, n - 1}(gen);
    });
    if (!CharacterDb::create(conn.get(), userId_, P.get_name(), P.get_race(), P.get_face(), P.get_hair(),
                             P.get_stone(), CharacterDb::starting_stats(server_->starting_stats(), P.get_race()),
                             start)) {
      res = Packet::SrvCreateCharReply::NAME_TAKEN;
    }
  } catch (const sqlpp::exception& e) {
    logger_->error("Creating a character failed: {}", e.what());
    res = Packet::SrvCreateCharReply::FAILED;
  }

  auto packet = Packet::SrvCreateCharReply::create(res);
  send(packet);

  return true;
}

namespace {
// The delete reply's time for a character that may not be deleted.
constexpr uint32_t refused_delete = 0xffffffff;
}  // namespace

bool CCharClient::sendCharDeleteReply(RoseCommon::Packet::CliDeleteCharReq&& P) {
  logger_->trace("CCharClient::sendCharDeleteReply");

  if (loginState_ == eSTATE::DEFAULT) {
    logger_->warn("Client {} is attempting to delete a char before logging in.", get_id());
    return true;
  }

  //TODO: change this to be variable
  if (P.get_charId() > 6) return false;

  uint32_t time = 0;

  if (P.get_isDelete()) {
    Core::Config& config = Core::Config::getInstance();
    if(config.charServer().instantCharDelete == false) {
      //TODO: allow the server owner to set the time. This will also require the ability to change the time in sql
      time = 60*60*24; // The default is one day from now
    } else {
      time = 0;
    }
  }

  auto conn = Core::connectionPool.getConnection<Core::Osirose>();
  // A clan's master is refused, with the original's time of 0xffffffff.
  if (!CharacterDb::set_delete_time(conn.get(), userId_, P.get_name(),
                                    P.get_isDelete() ? std::optional{std::chrono::seconds{time}} : std::nullopt)) {
    time = refused_delete;
  }

  auto packet = Packet::SrvDeleteCharReply::create(time, P.get_name());
  send(packet);
  return true;
}

void CCharClient::onDisconnected() {
  logger_->trace("CCharClient::onDisconnected()");
  Core::SessionTable session{};
  Core::AccountTable table{};
  auto conn = Core::connectionPool.getConnection<Core::Osirose>();
  const auto res = conn(sqlpp::select(table.online).from(table).where(table.id == userId_));
  if (!res.empty())
    if (res.front().online.value_or(0)) conn(sqlpp::delete_from(session).where(session.userid == userId_));
  conn(sqlpp::update(table).set(table.online = 0).where(table.id == userId_));
}

bool CCharClient::sendCharSelectReply(RoseCommon::Packet::CliSelectCharReq&& P) {
  logger_->trace("CCharClient::sendCharSelectReply");

  if (loginState_ == eSTATE::DEFAULT) {
    logger_->warn("Client {} is attempting to select a char before logging in.", get_id());
    return true;
  }

  const auto selected = CharacterDb::in_slot(characterRealId_, P.get_charId());
  if (!selected) {
    logger_->warn("Client {} is attempting to select a invalid character.", get_id());
    return false;
  }
  // if (characterRealId_[selected_id]) {
  //   logger_->warn("Client {} is attempting to select a character that is being deleted.", get_id());
  //   return false;
  // }
  
  //loginState_ = eSTATE::TRANSFERING;

  auto conn = Core::connectionPool.getConnection<Core::Osirose>();
  const Core::SessionTable sessions{};
  conn(sqlpp::update(sessions).set(sessions.charid = *selected).where(sessions.id == sessionId_));

  Core::CharacterTable table{};
  auto charRes = conn(sqlpp::select(table.map).from(table).where(table.id == *selected));
  uint16_t map_id = charRes.front().map;

  server_->load_user(weak_from_this(), *selected);

  charId_ = *selected;

  std::lock_guard<std::mutex> lock(server_->GetISCListMutex());
  for (auto &server : server_->GetISCList()) {
    if (server->get_type() == Isc::ServerType::MAP_MASTER && server->get_id() == channelId_) {
      auto packet = Packet::SrvSwitchServer::create(
          server->get_port() + map_id, sessionId_, 0,
          server->get_address());  // this should be set to the map server's encryption seed
      send(packet);
    }
  }

  return true;
}
