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

#include "ccharserver.h"
#include "ccharclient.h"
#include "ccharisc.h"
#include "epackettype.h"
#include "platform_defines.h"
#include "connection.h"
#include <unordered_set>
#include "isc_client_status.h"
#include "logconsole.h"

#include "chat_requests.h"
#include "chatroom_requests.h"
#include "clan_requests.h"
#include "clan_packets.h"
#include "clans_db.h"
#include "friends_db.h"
#include "memo_requests.h"
#include "messenger_requests.h"
#include "party_requests.h"

#include <algorithm>

using namespace RoseCommon;

void update_status(const Packet::IscClientStatus& packet, CCharServer& server, User& user) {
    auto logger = Core::CLog::GetLogger(Core::log_type::GENERAL).lock();
    static const char* status[] = {
        "CONNECTED",
        "DISCONNECTED",
        "SWITCHING",
        "AFK",
        "INVISIBLE"
    };
    const auto index = static_cast<size_t>(packet.get_status());
    logger->debug("Char {} now has status {}", user.get_name(), index < std::size(status) ? status[index] : "unknown");
    const bool isSwitching = user.get_status() == User::Status::SWITCHING ? true : false;
    const bool login = user.get_status() == User::Status::CONNECTING;
    user.set_status(packet.get_status());
    // we update the id every client on the map refers to when talking about this character. (this is different from the charId)
    user.set_entityId(packet.get_entityMapId());
    if (user.get_status() == User::Status::CONNECTED && isSwitching) {
        // reload the map
        Core::CharacterTable characterTable{};
        auto conn = Core::connectionPool.getConnection<Core::Osirose>();
        auto charRes = conn(sqlpp::select(characterTable.map)
                            .from(characterTable).where(characterTable.id == user.get_charId()));
        if (charRes.empty()) {
            logger->error("Error while trying to access the updated map of {}", user.get_name());
            return;
        }
        user.set_mapId(charRes.front().map);
    }
    if (user.get_status() == User::Status::CONNECTED) {
        // On a map (logged in or moved): its party knows where.
        Parties::Out out;
        server.parties().enter(user.get_charId(),
                               {user.get_name(), user.get_level(), user.get_mapId(), user.get_entityId(), true},
                               login, out);
        server.send(out);
        if (login) {
            Messenger::Out told;
            server.messenger().online(user.get_charId(), user.get_name(), told);
            server.send(std::move(told));
            Char::tell_memo_count(server, user);
            Char::clan_member(server, user);
        }
    } else if (user.get_status() == User::Status::DISCONNECTED) {
        server.unload_user(user.get_charId());
    }
}

CCharServer::CCharServer(bool _isc, CCharServer *server) : CRoseServer(_isc), client_count_(0), server_count_(0), iscServer_(server) {
    register_dispatcher(std::function{update_status});
    register_dispatcher(std::function{Char::party_request});
    register_dispatcher(std::function{Char::party_reply});
    register_dispatcher(std::function{Char::party_rule});
    register_dispatcher(std::function{Char::party_chat});
    register_dispatcher(std::function{Char::party_event});
    register_dispatcher(std::function{Char::whisper});
    register_dispatcher(std::function{Char::messenger});
    register_dispatcher(std::function{Char::messenger_chat});
    register_dispatcher(std::function{Char::memo});
    register_dispatcher(std::function{Char::clan_command});
    register_dispatcher(std::function{Char::clan_chat});
    register_dispatcher(std::function{Char::clan_mark_set});
    register_dispatcher(std::function{Char::clan_mark_req});
    register_dispatcher(std::function{Char::clan_mark_time});
    register_dispatcher(std::function{Char::clan_adjust});
    register_dispatcher(std::function{Char::chatroom});
    register_dispatcher(std::function{Char::chatroom_message});

    reactor_thread = std::thread([this]() {
        for (auto [res, task] = work_queue.pop_front(); res;) {
            {
                std::lock_guard<std::recursive_mutex> lock(access);
                std::invoke(std::move(task), *this);
            }
            auto [tmp_res, tmp_task] = work_queue.pop_front();
            res = tmp_res;
            task = std::move(tmp_task);
        }
    });
}

CCharServer::~CCharServer() {
    socket_->shutdown();
    work_queue.kill();
    reactor_thread.join();
}

void CCharServer::OnAccepted(std::unique_ptr<Core::INetwork> _sock) {
  //if (_sock->is_active()) {
    // Do Something?
    std::string _address = _sock->get_address();
    if (IsISCServer() == false) {
      std::lock_guard<std::mutex> lock(client_list_mutex_);
      std::shared_ptr<CCharClient> nClient = std::make_shared<CCharClient>(this, std::move(_sock));
      nClient->set_id(client_count_++);
      nClient->set_update_time( Core::Time::GetTickCount() );
      nClient->set_active(true);
      nClient->start_recv();
      logger_->info( "[{}] Client connected from: {}", nClient->get_id(),
                       _address.c_str());
      client_list_.push_front(std::move(nClient));
    } else {
      std::shared_ptr<CCharISC> nClient = std::make_shared<CCharISC>(this, std::move(_sock));
      nClient->set_update_time( Core::Time::GetTickCount() );
      nClient->set_active(true);
      logger_->info( "Server connected from: {}", _address.c_str() );
      // Listed before the first read: its ISC_SERVER_REGISTER can come at
      // once, and register_maps looks it up in the list.
      {
        std::lock_guard<std::mutex> lock(isc_list_mutex_);
        nClient->set_id(server_count_++);
        isc_list_.push_front(nClient);
      }
      nClient->start_recv();
    }
  //}
}

void CCharServer::register_maps(CCharISC* isc, const std::vector<uint16_t>& maps) {
    std::shared_ptr<RoseCommon::CRoseClient> ptr;
    {
        std::lock_guard<std::mutex> lock(isc_list_mutex_);
        for (const auto& p : isc_list_) {
            if (p.get() == isc) {
                ptr = p;
                break;
            }
        }
    }
    if (!ptr) {
        logger_->error("ISC server not found when registering maps!");
        return;
    }
    for (const auto& m : maps) {
        this->maps[m] = ptr;
    }
}

void CCharServer::transfer(RoseCommon::Packet::IscTransfer&& P) {
    const auto& m = P.get_maps();
    std::unordered_set<std::shared_ptr<CRoseClient>> set;
    if (m.empty()) {
        for (const auto& [m, p] : maps) {
            if (auto ptr = p.lock()) {
                set.insert(ptr);
            }
        }
    } else if (m.size() == 1 && m[0] == 0) {
        if (P.get_serverPacket()) {
            dispatch_packet(P.get_originatorId(),
                            RoseCommon::fetchPacket<true>(static_cast<const uint8_t*>(P.get_blob().data())));
        } else {
            dispatch_packet(P.get_originatorId(),
                            RoseCommon::fetchPacket<false>(static_cast<const uint8_t*>(P.get_blob().data())));
        }
        return;
    } else {
        for (const auto& mm : m) {
            if (auto ptr = maps[mm].lock()) {
                set.insert(ptr);
            }
        }
    }
    for (auto ptr : set) {
        ptr->send(P);
    }
}

void CCharServer::transfer_char(RoseCommon::Packet::IscTransferChar&& P) {
    std::vector<uint16_t> maps;
    for (auto name : P.get_names()) {
        if (const auto user = get_user(name); user) {
            maps.push_back(user.value()->get_mapId());
        }
    }
    std::unordered_set<std::shared_ptr<CRoseClient>> set;
    for (auto map : maps) {
        if (auto ptr = this->maps[map].lock()) {
            set.insert(ptr);
        }
    }
    for (auto ptr : set) {
        ptr->send(P);
    }
}

void CCharServer::send_map(uint16_t map, const RoseCommon::CRosePacket& p) {
    auto packet = RoseCommon::Packet::IscTransfer::create(0, {map});
    packet.set_serverPacket(p.get_server_packet());
    std::vector<uint8_t> blob;
    p.write_to_vector(blob);
    packet.set_blob(blob);
    if (auto ptr = maps[map].lock()) {
        ptr->send(packet);
    }
}

void CCharServer::send_char(uint32_t character, const RoseCommon::CRosePacket& packet) {
    const auto user = get_user(character);
    if (!user) {
        logger_->error("User {} not found!", character);
        return;
    }
    send_char(*user.value(), packet);
}

void CCharServer::send_char(const User& user, const RoseCommon::CRosePacket& p) {
    /*if (auto client = user.get_client().lock(); client) {
        client->send_packet(packet);
    }*/
    auto packet = RoseCommon::Packet::IscTransferChar::create({user.get_name()});
    packet.set_serverPacket(p.get_server_packet());
    std::vector<uint8_t> blob;
    p.write_to_vector(blob);
    packet.set_blob(blob);
    if (auto ptr = maps[user.get_mapId()].lock()) {
        ptr->send(packet);
    }
}

void CCharServer::send_char(const std::string& character, const RoseCommon::CRosePacket& packet) {
    const auto user = get_user(character);
    if (!user) {
        logger_->error("User {} not found!", character);
        return;
    }
    send_char(*user.value(), packet);
}

void CCharServer::send(const Parties::Out& out) {
    for (const auto& [to, packet] : out) send_char(to, *packet);
}

void CCharServer::send(Messenger::Out&& out) {
    while (!out.sends.empty() || !out.effects.empty()) {
        for (const auto& [to, packet] : out.sends) send_world(to, *packet);
        const auto effects = std::move(out.effects);
        out = {};
        try {
            auto conn = Core::connectionPool.getConnection<Core::Osirose>();
            for (const auto& effect : effects) {
                if (effect.kind == Messenger::Effect::Kind::Load) {
                    messenger_.loaded(effect.a, FriendsDb::load(conn.get(), effect.a), out);
                } else {
                    FriendsDb::apply(conn.get(), effect);
                }
            }
        } catch (const std::exception& e) {
            logger_->error("Friends list database error: {}", e.what());
        }
    }
}

void CCharServer::send_world(uint32_t charId, const RoseCommon::CRosePacket& packet) {
    const auto user = get_user(charId);
    if (const auto client = user ? (*user)->get_client().lock() : nullptr) client->send(packet);
}

void CCharServer::send(const Chatrooms::Out& out) {
    for (const auto& [to, packet] : out) send_world(to, *packet);
}

void CCharServer::send(Clans::Out&& out) {
    while (!out.sends.empty() || !out.shown.empty() || !out.effects.empty()) {
        for (const auto& [to, packet] : out.sends) send_world(to, *packet);
        for (const auto& shown : out.shown) send_char(shown.who, Clans::Packets::shown(shown));
        const auto effects = std::move(out.effects);
        out = {};
        try {
            auto conn = Core::connectionPool.getConnection<Core::Osirose>();
            for (const auto& effect : effects) {
                if (effect.kind == Clans::Effect::Kind::Load) {
                    clans_.loaded(effect.who, ClansDb::load(conn.get(), effect.who), out);
                } else if (effect.kind == Clans::Effect::Kind::Found) {
                    clans_.founded(effect.who, ClansDb::found(conn.get(), effect), out);
                } else if (effect.kind == Clans::Effect::Kind::Mark) {
                    const auto now = std::chrono::duration_cast<std::chrono::seconds>(
                        std::chrono::system_clock::now().time_since_epoch()).count();
                    clans_.marked(effect, ClansDb::set_mark(conn.get(), effect, now), now, out);
                } else if (effect.kind == Clans::Effect::Kind::MarkFor) {
                    clans_.mark_found(effect.who, effect.clan, ClansDb::mark_of(conn.get(), effect.clan), out);
                } else {
                    ClansDb::apply(conn.get(), effect);
                }
            }
        } catch (const std::exception& e) {
            logger_->error("Clan database error: {}", e.what());
        }
    }
}

bool CCharServer::dispatch_client(uint32_t charId, std::unique_ptr<RoseCommon::CRosePacket>&& packet) {
    return IsISCServer() ? dispatch_packet(charId, std::move(packet))
                         : iscServer_->dispatch_packet(charId, std::move(packet));
}

bool CCharServer::dispatch_packet(uint32_t charId, std::unique_ptr<RoseCommon::CRosePacket>&& packet) {
    if (!packet) {
        logger_->error("Empty/not parsable packet");
        return false;
    }
    if (!dispatcher.is_supported(*packet.get())) {
        logger_->error("Packet not supported!");
        return false;
    }
    if (!get_user(charId)) {
        logger_->error("User {} not loaded!", charId);
        return false;
    }
    work_queue.push_back([charId, packet = std::move(packet)](CCharServer& server) mutable {
        auto user = server.get_user(charId);
        if (!user) {
            server.logger_->warn("cancelling action on disconnected user");
            return;
        }
        server.dispatcher.dispatch(std::move(packet), server, std::forward<User&>(*user.value()));
    });
    return true;
}

std::optional<const User*const> CCharServer::get_user(const std::string& name) const {
    if (const auto result = std::find_if(users.begin(), users.end(), 
                                         [&name](const auto& user) { return user.second.get_name() == name; });
        result != users.end()) {
        return {&result->second};
    }
    return {};
}

std::optional<const User*const> CCharServer::get_user(uint32_t id) const {
    if (auto it = users.find(id); it != users.end()) {
        return {&it->second};
    }
    return {};
}

std::optional<const User*const> CCharServer::get_user(uint16_t id, uint16_t mapId) const {
    if (const auto result = std::find_if(users.begin(), users.end(), [id, mapId](const auto& user) {
            return user.second.get_mapId() == mapId && user.second.get_entityId() == id;
        }); result != users.end()) {
        return {&result->second};
    }
    return {};
}

std::optional<User*const> CCharServer::get_user(const std::string& name) {
    if (auto result = std::find_if(users.begin(), users.end(), 
                                   [&name](const auto& user) { return user.second.get_name() == name; });
        result != users.end()) {
        return {&result->second};
    }
    return {};
}

std::optional<User*const> CCharServer::get_user(uint32_t id) {
    if (auto it = users.find(id); it != users.end()) {
        return {&it->second};
    }
    return {};
}
    
std::optional<User*const> CCharServer::get_user(uint16_t id, uint16_t mapId) {
    if (auto result = std::find_if(users.begin(), users.end(), [id, mapId](const auto& user) {
            return user.second.get_mapId() == mapId && user.second.get_entityId() == id;
        }); result != users.end()) {
        return {&result->second};
    }
    return {};
}

void CCharServer::load_user(std::weak_ptr<CCharClient> client, uint32_t id) {
    if (IsISCServer() == false) {
        iscServer_->load_user(client, id);
        return;
    }
    // From a client's network thread: the reactor uses the users too.
    std::lock_guard<std::recursive_mutex> lock(access);
    Core::CharacterTable characterTable{};

    auto conn = Core::connectionPool.getConnection<Core::Osirose>();

    auto charRes = conn(sqlpp::select(characterTable.name, characterTable.map, characterTable.level, characterTable.job)
                          .from(characterTable).where(characterTable.id == id));

    if (charRes.empty()) {
        return;
    }
    User user(client, std::string{charRes.front().name}, id, charRes.front().map);
    user.set_level(static_cast<uint16_t>(charRes.front().level));
    user.set_job(static_cast<int16_t>(charRes.front().job.value_or(0)));

    users.emplace(std::make_pair(id, user));
}

void CCharServer::unload_user(uint32_t id) {
    if (IsISCServer() == false) {
        iscServer_->unload_user(id);
    } else {
        // Also from a client's destructor, on its network thread.
        std::lock_guard<std::recursive_mutex> lock(access);
        Parties::Out out;
        parties_.offline(id, out);
        Messenger::Out told;
        messenger_.offline(id, told);
        Clans::Out clan;
        clans_.offline(id, clan);
        Chatrooms::Out room;
        chatrooms_.offline(id, room);
        users.erase(id);
        send(out);
        send(std::move(told));
        send(std::move(clan));
        send(room);
    }
}
