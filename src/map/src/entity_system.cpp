#include "entity_system.h"
#include "systems/movement.h"
#include "map/party.h"
#include "map/trade.h"
#include "items/shops.h"
#include "items/wishlist_db.h"
#include "connection.h"
#include "cmapclient.h"
#include "cmapserver.h"
#include "enumerate.h"
#include "itemdb.h"
#include <ranges>
#include "config.h"
#include <entt.hpp>
#include "components/basic_info.h"
#include "components/client.h"
#include "components/computed_values.h"
#include "components/combat.h"
#include "components/destination.h"
#include "components/faction.h"
#include "components/character_graphics.h"
#include "components/guild.h"
#include "components/hotbar.h"
#include "components/quests.h"
#include "components/inventory.h"
#include "components/item.h"
#include "components/level.h"
#include "components/life.h"
#include "components/lua.h"
#include "components/magic.h"
#include "components/mob.h"
#include "components/npc.h"
#include "components/owner.h"
#include "components/player_spawn.h"
#include "components/revive_point.h"
#include "components/muted.h"
#include "components/brain.h"
#include "components/pace.h"
#include "systems/ai.h"
#include "pk.h"
#include "teams.h"
#include "components/position.h"
#include "components/spawner.h"
#include "components/skills.h"
#include "components/stamina.h"
#include "components/stats.h"
#include "components/battle_stats.h"
#include "combat/battle_stats.h"
#include "combat/revive.h"
#include "gm/commands.h"
#include "combat/speed.h"
#include "combat/swing.h"
#include "combat/weight.h"
#include "components/status_effects.h"
#include "components/target.h"
#include "components/wishlist.h"
#include "components/warpgate.h"

#include "chat/normal_chat.h"
#include "chat/whisper_chat.h"
#include "chat/allied_chat.h"
#include "map/clan.h"
#include "chat/shout_chat.h"
#include "map/change_map.h"
#include "mouse/mouse_cmd.h"
#include "combat/combat.h"
#include "combat/player.h"
#include "items/consumables.h"
#include "items/inventory.h"
#include "items/loot.h"
#include "items/store.h"
#include "items/bank.h"
#include "items/bank_db.h"
#include "items/repair.h"
#include "items/craft.h"
#include "items/make.h"
#include "items/ammo.h"
#include "hotbar.h"
#include "quests/quest_log.h"
#include "quests/objects.h"
#include "quests/requests.h"
#include "quests/timers.h"
#include "components/event_object.h"
#include "world_clock.h"
#include "skills/learning.h"
#include "skills/passives.h"
#include "skills/state_system.h"
#include "skills/cast_position.h"
#include "skills/cast_self.h"
#include "skills/cast_target.h"
#include "skills/casting.h"
#include "skills/control.h"
#include "skills/summon_life.h"
#include "systems/call_in.h"
#include "skills/skills_db.h"
#include "riding/ride.h"
#include "riding/two_seats.h"
#include "components/two_seats.h"
#include "components/bank.h"

#include "utils/transfer_to_char_server.h"
#include "utils/transfer_to_char.h"

#include "random.h"

#include "cli_party_req.h"
#include "srv_party_req.h"
#include "srv_party_reply.h"
#include "cli_party_reply.h"
#include "cli_party_rule.h"
#include "srv_party_chat.h"
#include "srv_party_levelexp.h"
#include "srv_party_member.h"
#include "srv_party_rule.h"

#include "srv_remove_object.h"
#include "srv_switch_server.h"
#include "srv_teleport_reply.h"
#include "isc_client_status.h"


#include <algorithm>
#include <utility>
#include <cmath>
#include <set>

void update_command(EntitySystem& entitySystem, Entity entity) {
    if (!entitySystem.has_component<Component::ComputedValues>(entity)) {
        return;
    }
    using RoseCommon::Command;
    auto& computed = entitySystem.get_component<Component::ComputedValues>(entity);
    if (entitySystem.has_component<Component::Destination>(entity)) {
        computed.command = Command::MOVE;
    } else if (entitySystem.has_component<Component::Target>(entity) && entitySystem.has_component<Component::Combat>(entity)) {
        computed.command = Command::ATTACK;
    } else {
        computed.command = Command::STOP;
    }
}

void destroy_lua(Registry& registry, Entity entity) {
    {
        auto* lua = registry.try_get<Component::ItemLua>(entity);
        if (lua) {
            if (const auto tmp = lua->api.lock()) {
                tmp->on_delete();
            }
        }
    }
    {
        auto* lua = registry.try_get<Component::NpcLua>(entity);
        if (lua) {
            if (const auto tmp = lua->api.lock()) {
                tmp->on_delete();
            }
        }
    }
}

void check_for_target(EntitySystem& self, Entity entity) {
    const auto* target = self.try_get_component<Component::Target>(entity);
    if (target && self.is_valid(target->target) && self.has_component<Component::Item>(target->target)) {
        // At an item: its client asks to pick it up (PAKCS_PICKUP_ITEM_REQ).
        self.remove_component<Component::Target>(entity);
    } else if (target && !self.is_valid(target->target)) {
        // the target is not valid anymore, removing
        self.remove_component<Component::Target>(entity);
    }
}

EntitySystem::EntitySystem(uint16_t map_id, CMapServer *server, std::shared_ptr<const GameData> data,
                           const std::string& lua_script, std::chrono::milliseconds maxTimePerUpdate) :
    loading(true),
    maxTimePerUpdate(maxTimePerUpdate),
    lua_loader(*this, map_id, lua_script),
    server(server) {
    logger = Core::CLog::GetLogger(Core::log_type::GENERAL).lock();

    if (!data) throw std::invalid_argument("EntitySystem needs the game data");
    registry_.set<std::shared_ptr<const GameData>>(std::move(data));
    registry_.set<Outbox>();
    registry_.set<Items::BankStore>(Items::database_banks());
    Pk::start(registry_, map_id);
    // The GM command levels, with the config's changes (MapManager warns
    // about names that are no command's).
    registry_.set<Gm::Levels>().set(Core::Config::getInstance().mapServer().gmCommandLevels);


    // register recurrent stoof (like saving every 5min)
    using namespace std::chrono_literals;
    add_recurrent_timer(5min, [](EntitySystem& self) {
        self.logger->trace("Saving characters on map");
        self.registry_.view<Component::Client>().each([&self](auto entity, auto &client_ptr) {
            (void)client_ptr;
            self.save_character(entity);
        });
        self.save_npc_vars();
    });

    add_recurrent_timer(100ms, [](EntitySystem& self) {
        // Guests go where their carts went.
      Riding::carry_passengers(self);

      // we can use std::for_each(std::execution::par, view.begin(), view.end()) if we need more speed here
        self.registry_.view<Component::Stats, Component::Inventory, Component::ComputedValues>().each([&self](auto entity, [[maybe_unused]] auto& stats, [[maybe_unused]] auto& inv, auto& computed) {
            Battle::walk_if_loaded(self.registry_, entity);
            computed.weightRate = Battle::weight_rate(self.registry_, entity);
            // Sitting keeps the speed it stands up to.
            if (computed.moveMode != RoseCommon::MoveMode::SITTING) computed.runSpeed = Battle::move_speed(self.registry_, entity);
            computed.atkSpeed = static_cast<uint16_t>(Battle::attack_speed(self.registry_, entity));
            computed.attackRange = Battle::attack_range(self.registry_, entity);
        });
    });

    // What has lain on the ground long enough goes.
    add_recurrent_timer(1s, [](EntitySystem& self) { Items::tidy_loot(self, Items::Clock::now()); });

    // States that ran out end.
    add_recurrent_timer(100ms, [](EntitySystem& self) { Effects::expire_all(self.registry_, Effects::Clock::now()); });
    // Poison takes its value a second (CIngSTATUS::Proc).
    add_recurrent_timer(1s, [](EntitySystem& self) { Control::poison(self.registry_); });
    // A summon's life time takes its value a second.
    add_recurrent_timer(1s, [](EntitySystem& self) { Summon::life_time(self.registry_); });
    // Skills on their way walk into range, start or land.
    add_recurrent_timer(50ms, [](EntitySystem& self) { Casting::update(self, Casting::Clock::now()); });

    // The monsters' Stop checks (each its script's idle interval apart) and
    // chases.
    add_recurrent_timer(100ms, [](EntitySystem& self) {
        const auto now = Systems::Ai::Clock::now();
        Systems::Ai::think(self.registry_, now, Battle::dice());
        Systems::Ai::chase(self.registry_, now, Battle::dice());
        Systems::CallIn::arrive(self, now);  // the monsters the scripts called in
        QuestTimers::run(self, now);         // the triggers quests left for later
        Summon::hand_gifts(self);            // what the scripts gave
    });

    prevTime = Core::Time::GetTickCount();
    add_recurrent_timer(50ms, [](EntitySystem& self) {
      auto dt = std::chrono::duration_cast<std::chrono::milliseconds>(Core::Time::GetTickCount() - self.prevTime).count();

      self.move_walkers(std::chrono::milliseconds{dt});

      // we can use std::for_each(std::execution::par, view.begin(), view.end()) if we need more speed here
      dt = std::chrono::duration_cast<std::chrono::milliseconds>(Core::Time::GetTickCount() - self.prevTime).count();
      self.registry_.view<Component::Level, Component::Life, Component::ComputedValues>().each([&self, &dt](auto entity, [[maybe_unused]] auto& level, [[maybe_unused]] auto& life, [[maybe_unused]] auto& values) {
        Combat::update(self, entity, dt);
      });
      Items::brew(self.registry_, static_cast<uint32_t>(dt));
      self.prevTime = Core::Time::GetTickCount();
    });

    // callback for removing objects
    registry_.on_destroy<Component::Position>().connect<&EntitySystem::remove_object>(this);

    // callback for nearby calculations
    registry_.on_construct<Component::Position>().connect<&Nearby::add_entity>(&nearby);

    // callback for updating the name_to_entity mapping
    registry_.on_construct<Component::BasicInfo>().connect<&EntitySystem::register_name>(this);
    registry_.on_destroy<Component::BasicInfo>().connect<&EntitySystem::unregister_name>(this);

    // The townspeople's quest variables, and the map's event objects.
    registry_.set<QuestObjects::NpcVars>();
    registry_.set<QuestTimers::ZoneRuns>();
    if (const auto events = game_data().event_objects.find(map_id); events != game_data().event_objects.end()) {
        for (const auto& row : events->second) create_event_object(map_id, row);
    }

    // callback for destroying lua
    registry_.on_destroy<Component::ItemLua>().connect<&destroy_lua>();

    // dispatcher registration
    register_dispatcher(std::function{Chat::normal_chat});
    register_dispatcher(std::function{Chat::whisper_chat});
    register_dispatcher(std::function{Chat::whisper_chat_srv});
    register_dispatcher(std::function{Chat::shout_chat});
    register_dispatcher(std::function{Chat::allied_chat});
    register_dispatcher(std::function{Chat::allied_shout});
    register_dispatcher(std::function{Chat::announce_chat_srv});
    register_dispatcher(std::function{Map::change_map_request});
    register_dispatcher(std::function{Map::teleport_request});
    register_dispatcher(std::function{Mouse::mouse_cmd});
    register_dispatcher(std::function{Mouse::stop_moving});
    register_dispatcher(std::function{Combat::attack});
    register_dispatcher(std::function{Combat::hp_request});
    register_dispatcher(std::function{Battle::revive});
    register_dispatcher(std::function{Battle::set_revive_point});
    register_dispatcher(std::function{Battle::revived_elsewhere});
    register_dispatcher(std::function{Pk::told});
    register_dispatcher(std::function{Gm::isc});
    register_dispatcher(std::function{Player::add_stat});
    register_dispatcher(std::function{Player::toggle_player_move});
    register_dispatcher(std::function{Battle::weight_request});
    register_dispatcher(std::function{Player::set_animation});
    register_dispatcher(std::function{Items::equip_item_packet});
    register_dispatcher(std::function{Riding::mount_part});
    register_dispatcher(std::function{Riding::ride_request});
    register_dispatcher(std::function{Items::equip_projectile});
    register_dispatcher(std::function{Hotbars::set_icon});
    register_dispatcher(std::function{QuestRequests::request});
    register_dispatcher(std::function{Skillset::level_request});
    register_dispatcher(std::function{SkillCast::cast_self});
    register_dispatcher(std::function{SkillCast::cast_target});
    register_dispatcher(std::function{SkillCast::cast_position});
    register_dispatcher(std::function{Items::use_item_packet});
    register_dispatcher(std::function{Items::pickup_item_packet});
    register_dispatcher(std::function{Items::store_trade});
    register_dispatcher(std::function{Trade::request});
    register_dispatcher(std::function{Trade::offer});
    register_dispatcher(std::function{Shops::set_wish});
    register_dispatcher(std::function{Shops::open});
    register_dispatcher(std::function{Shops::close});
    register_dispatcher(std::function{Shops::list});
    register_dispatcher(std::function{Shops::buy});
    register_dispatcher(std::function{Shops::sell});
    // The client sends its sells under the reply's number.
    register_dispatcher(RoseCommon::ePacketType::PAKCS_SHOP_BUYSELL_REPLY, std::function{Shops::sell});
    register_dispatcher(std::function{Items::bank_list_packet});
    register_dispatcher(std::function{Items::bank_move_item});
    register_dispatcher(std::function{Items::bank_move_money});
    register_dispatcher(std::function{Items::repair_at_npc});
    register_dispatcher(std::function{Items::repair_with_tool_packet});
    register_dispatcher(std::function{Items::appraise});
    register_dispatcher(std::function{Items::drop_item_packet});
    register_dispatcher(std::function{Items::craft_enhance_packet});
    register_dispatcher(std::function{Items::make_item_packet});
    register_dispatcher(std::function{Items::craft_report});
    register_dispatcher(std::function{Party::request});
    register_dispatcher(std::function{Utils::transfer_to_char<RoseCommon::Packet::SrvPartyReq>});
    register_dispatcher(std::function{Utils::transfer_to_char_server<RoseCommon::Packet::CliPartyReply>});
    register_dispatcher(std::function{Utils::transfer_to_char<RoseCommon::Packet::SrvPartyReply>});
    register_dispatcher(std::function{Utils::transfer_to_char_server<RoseCommon::Packet::CliPartyRule>});
    register_dispatcher(std::function{Party::chat});
    register_dispatcher(std::function{Party::isc_party});
    register_dispatcher(std::function{Clan::command});
    register_dispatcher(std::function{Clan::isc_clan});
    register_dispatcher(std::function{Party::warp});
    register_dispatcher(std::function{Utils::transfer_to_char<RoseCommon::Packet::SrvPartyMember>});
    register_dispatcher(std::function{Utils::transfer_to_char<RoseCommon::Packet::SrvPartyRule>});
    register_dispatcher(std::function{Utils::transfer_to_char<RoseCommon::Packet::SrvPartyLevelexp>});
    register_dispatcher(std::function{Utils::transfer_to_char<RoseCommon::Packet::SrvPartyChat>});
    register_dispatcher(std::function{Utils::transfer_to_char<RoseCommon::Packet::SrvPartyMemberUpdate>});

    // load npc/mob/warpgates/spawn points lua
    if (!lua_script.empty()) lua_loader.load_file(lua_script);
    loading = false;
}

uint16_t EntitySystem::get_free_id() {
    return idManager.get_free_id();
}

void EntitySystem::remove_spawner(Registry&, Entity entity) {
    logger->trace("EntitySystem::remove_spawner");
    auto& spawner = get_component<Component::Spawner>(entity);
    spawner.callback.cancel();
}

void EntitySystem::remove_object(Registry& r, Entity entity) {
    logger->trace("EntitySystem::remove_object");
    if (auto* basicInfo = try_get_component<Component::BasicInfo>(entity); basicInfo && basicInfo->id) {
        send_nearby_except_me(entity, RoseCommon::Packet::SrvRemoveObject::create(basicInfo->id));
        idManager.release_id(basicInfo->id);
        id_to_entity.erase(basicInfo->id);
        basicInfo->id = 0;
    }
    nearby.remove_entity(r, entity);
}

uint32_t EntitySystem::get_world_time() const {
    return WorldClock::now(registry_);
}

bool EntitySystem::is_valid(Entity entity) const {
    return registry_.valid(entity);
}

void EntitySystem::register_name(Registry&, Entity entity) {
    //logger->trace("EntitySystem::register_name");
    const auto& basicInfo = get_component<Component::BasicInfo>(entity);
    if (basicInfo.name.size()) {
        name_to_entity.insert({basicInfo.name, entity});
    }
    if (basicInfo.id) {
        id_to_entity.insert({basicInfo.id, entity});
    }
}

void EntitySystem::unregister_name(Registry&, Entity entity) {
    logger->trace("EntitySystem::unregister_name");
    const auto& basic = get_component<Component::BasicInfo>(entity);
    if (basic.name.size()) {
        name_to_entity.erase(basic.name);
    }
    if (basic.id) {
        id_to_entity.erase(basic.id);
    }
}

Entity EntitySystem::get_entity_from_name(const std::string& name) const {
    auto res = name_to_entity.find(name);
    if (res != name_to_entity.end())
        return res->second;
    return entt::null;
}

Entity EntitySystem::get_entity_in_view(Entity viewer, uint16_t id) const {
    const Entity entity = get_entity_from_id(id);
    const auto* seen = try_get_component<Component::Position>(entity);
    const auto* from = try_get_component<Component::Position>(viewer);
    if (!seen || !from || seen->map != from->map || !nearby.is_nearby(*this, viewer, entity)) {
        return entt::null;
    }
    return entity;
}

Entity EntitySystem::get_entity_from_id(uint16_t id) const {
    auto res = id_to_entity.find(id);
    if (res != id_to_entity.end())
        return res->second;
    return entt::null;
}

void EntitySystem::load_npc_vars() {
    try {
        auto conn = Core::connectionPool.getConnection<Core::Osirose>();
        QuestObjects::restore(registry_, QuestObjects::load(conn.get()));
    } catch (const std::exception& e) {
        logger->error("Could not load the NPCs' quest variables: {}", e.what());
    }
}

void EntitySystem::save_npc_vars() {
    auto& vars = registry_.ctx<QuestObjects::NpcVars>();
    if (vars.changed.empty()) return;
    try {
        auto conn = Core::connectionPool.getConnection<Core::Osirose>();
        QuestObjects::save(conn.get(), vars);
    } catch (const std::exception& e) {
        logger->error("Could not save the NPCs' quest variables: {}", e.what());
    }
}

void EntitySystem::stop() {
    std::lock_guard<std::recursive_mutex> lock(access);
    save_npc_vars();
    work_queue.kill();
    registry_.on_construct<Component::Position>().disconnect<&Nearby::add_entity>(&nearby);
    registry_.on_destroy<Component::Position>().disconnect<&EntitySystem::remove_object>(this);
    registry_.on_construct<Component::BasicInfo>().disconnect<&EntitySystem::register_name>(this);
    registry_.on_destroy<Component::BasicInfo>().disconnect<&EntitySystem::unregister_name>(this);
}

bool EntitySystem::dispatch_packet(Entity entity, std::unique_ptr<RoseCommon::CRosePacket>&& packet) {
    if (!packet) {
        return false;
    }
    if (!dispatcher.is_supported(*packet.get())) {
        return false;
    }
    add_task([entity, packet = std::move(packet)](EntitySystem& entitySystem) mutable {
        // Not for an entity that is gone by now, or not loaded yet (null): a
        // client's packets can arrive before its character or after it left.
        if (!entitySystem.registry_.valid(entity)) return;
        if (!Systems::may_act(entitySystem.registry_, entity, packet->get_type())) return;
        entitySystem.dispatcher.dispatch(std::move(packet), entitySystem, std::move(entity));
    });
    return true;
}

void EntitySystem::move_walkers(std::chrono::milliseconds dt_ms) {
    auto& self = *this;
    const auto dt = dt_ms.count();
    self.registry_.view<Component::Position, Component::Destination, Component::ComputedValues>().each([&self, &dt](auto entity, auto& pos, auto& dest, auto& values) {
      // runSpeed is in cm a second, as the client walks it.
      const float step = values.runSpeed * static_cast<float>(dt) / 1000.f;
      const float dx = dest.x - pos.x;
      const float dy = dest.y - pos.y;
      const float distance = std::sqrt(dx * dx + dy * dy);
      if (distance <= step || distance <= 0.0001f) {
        Systems::spent_moving(self.registry_, entity, distance);
        // Read before the remove: the pool moves another's destination into
        // its place, and the walker went there.
        const float to_x = dest.x, to_y = dest.y;
        self.remove_component<Component::Destination>(entity);
        self.update_position(entity, to_x, to_y);
        check_for_target(self, entity);
      } else {
        const float part = step / distance;
        Systems::spent_moving(self.registry_, entity, step);
        self.update_position(entity, pos.x + dx * part, pos.y + dy * part);
      }
    });
}

void EntitySystem::run() {
    for (auto [res, task] = work_queue.pop_front(); res;) {
        {
            std::lock_guard<std::recursive_mutex> lock(access);
            std::invoke(std::move(task), *this);
            send_outbox();
        }
        auto [tmp_res, tmp_task] = work_queue.pop_front();
        res = tmp_res;
        task = std::move(tmp_task);
    }
}

void EntitySystem::send_outbox() {
    const auto messages = std::exchange(registry_.ctx<Outbox>().messages, {});
    for (const auto& message : messages) {
        switch (message.to) {
            case Outbox::To::Entity: send_to(message.entity, *message.packet); break;
            case Outbox::To::Nearby: send_nearby(message.entity, *message.packet); break;
            case Outbox::To::NearbyExceptMe: send_nearby_except_me(message.entity, *message.packet); break;
            case Outbox::To::Map: send_map(*message.packet); break;
            case Outbox::To::Character: send_to_chars(*message.packet, {message.character}); break;
            case Outbox::To::OtherMap: send_to_maps(*message.packet, {message.map}); break;
            case Outbox::To::CharServer:
                if (const auto* info = registry_.try_get<Component::BasicInfo>(message.entity)) {
                    send_to_char_server(*message.packet, info->charId);
                }
                break;
        }
    }
    for (const auto entity : std::exchange(registry_.ctx<Outbox>().closing, {})) {
        const auto* client = registry_.try_get<Component::Client>(entity);
        if (auto ptr = client ? client->client.lock() : nullptr) ptr->shutdown();
    }
}

void EntitySystem::send_map(const RoseCommon::CRosePacket& packet) const {
    registry_.view<const Component::Client>().each([&packet](auto entity, const auto &client_ptr) {
        (void)entity;
        if (auto client = client_ptr.client.lock()) {
            client->send(packet);
        }
    });
}

void EntitySystem::send_nearby(Entity entity, const RoseCommon::CRosePacket& packet) const {
    registry_.view<const Component::Client>().each([entity, this, &packet](auto other, const auto &client_ptr) {
        if (!nearby.is_nearby(*this, entity, other)) return;
        if (auto client = client_ptr.client.lock()) {
            client->send(packet);
        }
    });
}

void EntitySystem::send_nearby_except_me(Entity entity, const RoseCommon::CRosePacket& packet) const {
    registry_.view<const Component::Client>().each([entity, this, &packet](auto other, const auto &client_ptr) {
        if (other != entity) {
            if (!nearby.is_nearby(*this, entity, other)) return;
            if (auto client = client_ptr.client.lock()) {
                client->send(packet);
            }
        }
    });
}

void EntitySystem::send_to(Entity entity, const RoseCommon::CRosePacket& packet, bool force) const {
    if (const auto client_ptr = registry_.try_get<Component::Client>(entity)) {
        if (auto client = client_ptr->client.lock()) {
            client->send(packet, force);
        }
    }
}

void EntitySystem::send_to_entity(Entity entity, Entity other) const {
    if (try_get_component<Component::Npc>(other)) {
        send_to(entity, CMapClient::create_srv_npc_char(*this, other));
    } else if (try_get_component<Component::Mob>(other)) {
        send_to(entity, CMapClient::create_srv_mob_char(*this, other));
    } else if (try_get_component<Component::Client>(other)) {
        send_to(entity, CMapClient::create_srv_player_char(*this, other));
        // A guest, or a driver with one: the cart's two seats.
        if (const auto seated = Riding::seated(registry_, other)) {
            if (const auto* carrying = try_get_component<Component::Carrying>(other); carrying && carrying->guest != entity) {
                send_to(entity, CMapClient::create_srv_player_char(*this, carrying->guest));
            }
            send_to(entity, *seated);
        }
    } else if (try_get_component<Component::Item>(other)) {
        send_to(entity, CMapClient::create_srv_drop_item(*this, other));
    } else if (try_get_component<Component::EventObject>(other)) {
        send_to(entity, QuestObjects::appearance(registry_, other));
    }
}

void EntitySystem::delete_entity(Entity entity) {
    add_task([entity](EntitySystem& entitySystem) {
        entitySystem.logger->debug("Deleting entity {}", entity);
        if (entity == entt::null || !entitySystem.registry_.valid(entity)) {
            return;
        }
        Riding::let_out(entitySystem.registry_, entity);
        Trade::end(entitySystem.registry_, entity);
        Shops::end(entitySystem.registry_, entity);
        if (auto* basicInfo = entitySystem.try_get_component<Component::BasicInfo>(entity)) {
            entitySystem.send_nearby_except_me(entity, RoseCommon::Packet::SrvRemoveObject::create(basicInfo->id));
            entitySystem.idManager.release_id(basicInfo->id);
            entitySystem.id_to_entity.erase(basicInfo->id);
            basicInfo->id = 0;
        }
        if (auto* owner = entitySystem.try_get_component<Component::Owner>(entity)) {
            // we have an owner, update it
            if (auto* spawner = entitySystem.try_get_component<Component::Spawner>(owner->owner)) {
                spawner->mobs.erase(std::remove(spawner->mobs.begin(), spawner->mobs.end(), entity), spawner->mobs.end());
            }
        }
        // we delete all entities owned by this entity except if it's an item, then we allow it for everybody
        entitySystem.registry_.view<Component::Owner>().each([&entitySystem, entity](auto en, auto& owner) {
            if (owner.owner == entity) {
                if (!entitySystem.has_component<Component::Item>(en)) {
                    entitySystem.delete_entity(en);
                } else {
                    entitySystem.remove_component<Component::Owner>(en);
                    auto& basicInfo = entitySystem.get_component<Component::BasicInfo>(en);
                    basicInfo.teamId = basicInfo.id;
                }
            }
        });
        // we remove the target from others as it is deleted
        entitySystem.registry_.view<Component::Target>().each([&entitySystem, entity](auto en, auto& target) {
            if (target.target == entity) {
                entitySystem.remove_component<Component::Target>(en);
            }
        });
        if (auto* inv = entitySystem.try_get_component<Component::Inventory>(entity)) {
            for (auto & item : inv->items) {
                if (item != entt::null) {
                    entitySystem.delete_entity(item);
                }
            }
        }
        entitySystem.registry_.destroy(entity);
    });
}

void EntitySystem::update_position(Entity entity, float x, float y) {
    if (entity == entt::null) return;
    auto* pos = try_get_component<Component::Position>(entity);
    float old_x = 0, old_y = 0;
    bool is_added = false;
    if (!pos) {
        pos = &add_component<Component::Position>(entity);
        pos->z = 0;
        is_added = true;
    } else {
        old_x = pos->x;
        old_y = pos->y;
        // Out of view (loading, or teleported on this map): it only moves;
        // its map request brings it into view.
        if (!nearby.is_listed(registry_, entity)) {
            pos->x = x;
            pos->y = y;
            return;
        }
    }
    // A step inside its cell changes nobody's view: no before and after
    // lists, each a walk over everything in view.
    const bool same_view = !is_added && nearby.stays_in_cell(entity, old_x, old_y, x, y);
    const auto old_nearby = same_view ? std::vector<Entity>{} : get_nearby(entity);

    pos->x = x;
    pos->y = y;
    nearby.update_position(entity, old_x, old_y, x, y);

    // check for warpgates if entity can be teleported
    if (has_component<Component::BasicInfo>(entity) && has_component<Component::Client>(entity)) {
        registry_.view<Component::Warpgate, Component::Destination>().each([this, pos, entity](auto, auto& warpgate, auto& destination) {
            if (!warpgate.is_point_in(pos->x, pos->y, pos->z)) {
                return;
            }
            float x = destination.x;
            float y = destination.y;
            uint16_t map = warpgate.dest_map;
            add_task([entity, x, y, map](EntitySystem& self) {
                self.teleport_entity(entity, x, y, map);
            });
        });
    }

    if (same_view) return;
    const auto new_nearby = get_nearby(entity);
    std::vector<Entity> to_remove;
    std::vector<Entity> to_add;
    std::set_difference(old_nearby.begin(), old_nearby.end(), new_nearby.begin(), new_nearby.end(), std::back_inserter(to_remove));
    std::set_difference(new_nearby.begin(), new_nearby.end(), old_nearby.begin(), old_nearby.end(), std::back_inserter(to_add));

    if (!is_added) {
        const auto& basicInfo = get_component<Component::BasicInfo>(entity);
        for (const auto other : to_remove) {
            send_to(other, RoseCommon::Packet::SrvRemoveObject::create(basicInfo.id));
            if (const auto* basic = try_get_component<Component::BasicInfo>(other)) {
                send_to(entity, RoseCommon::Packet::SrvRemoveObject::create(basic->id));
            }
        }
    }
    for (const auto other : to_add) {
        send_to_entity(entity, other);
        send_to_entity(other, entity);
    }
}

void EntitySystem::out_of_view(Entity entity) { nearby.remove_entity(registry_, entity); }

void EntitySystem::leave_view(Entity entity) {
    if (!nearby.is_listed(registry_, entity)) return;
    const auto& basic = get_component<Component::BasicInfo>(entity);
    for (const auto other : get_nearby(entity)) {
        if (!has_component<Component::Client>(other)) continue;
        registry_.ctx<Outbox>().send(Outbox::To::Entity, other, RoseCommon::Packet::SrvRemoveObject::create(basic.id));
    }
    out_of_view(entity);
}

bool EntitySystem::enter_view(Entity entity) {
    if (nearby.is_listed(registry_, entity)) return false;
    nearby.add_entity(registry_, entity);
    return true;
}

void EntitySystem::teleport_entity(Entity entity, float x, float y, uint16_t map_id) {
    logger->trace("EntitySystem::teleport_entity");
    logger->debug("Teleporting {} to {}-{}-{}", entity, map_id, x, y);
    remove_component<Component::Target>(entity);
    remove_component<Component::Destination>(entity);
    // A ride ends here: the guest stays behind; so do a trade and a shop.
    Riding::let_out(registry_, entity);
    Trade::end(registry_, entity);
    Shops::end(registry_, entity);
    auto& pos = get_component<Component::Position>(entity);
    if (pos.map == map_id) {
        // On the same map too, as the original: out of everyone's view, back
        // in it when its client asks for the map (enter_view). Moved in view,
        // and then announced by the map request, it came twice to everyone
        // around.
        const auto& basic = get_component<Component::BasicInfo>(entity);
        leave_view(entity);
        const auto& computed_values = get_component<Component::ComputedValues>(entity);
        send_to(entity, RoseCommon::Packet::SrvTeleportReply::create(
            basic.id,
            map_id,
            x,
            y,
            computed_values.moveMode,
            0 // computed_values.rideMode (FIXME: we don't have it yet)
        ));
        pos.x = x;
        pos.y = y;
    } else {
        // The player's own queued packets go out first: once the client
        // switches, its map client drops what is not forced (the tutorial
        // warp's quest reply, whose next trigger gives the Identification).
        auto& queued = registry_.ctx<Outbox>().messages;
        std::vector<Outbox::Message> kept;
        for (auto& message : queued) {
            if (message.to == Outbox::To::Entity && message.entity == entity) send_to(entity, *message.packet);
            else kept.push_back(std::move(message));
        }
        queued = std::move(kept);
        // Out of everyone's view before it moves: its delete later finds no one
        // near its new place, and those who saw it would keep its avatar.
        const auto& basic = get_component<Component::BasicInfo>(entity);
        send_to_char_server(RoseCommon::Packet::IscClientStatus::create(basic.id,
                            RoseCommon::Packet::IscClientStatus::Status::SWITCHING), basic.charId);
        leave_view(entity);
        pos.x = x;
        pos.y = y;
        pos.map = map_id;
        save_character(entity);
        if (const auto client_ptr = registry_.try_get<Component::Client>(entity)) {
            if (auto client = client_ptr->client.lock()) {
                client->switch_server();
                auto& config = Core::Config::getInstance();
                // force send the packet as the client isn't on the map anymore technically
                send_to(entity, RoseCommon::Packet::SrvSwitchServer::create(
                    config.mapServer().clientPort + map_id,
                    client->get_session_id(),
                    0,
                    config.serverData().externalIp
                ), true);
            }
        }
    }
}

std::vector<Entity> EntitySystem::get_nearby(Entity entity) const {
    const auto res = nearby.get_nearby(*this, entity);
    for (auto en : res) {
        update_command(*const_cast<EntitySystem*>(this), en);
    }
    return res;
}

std::future<Entity> EntitySystem::load_character(uint32_t charId, uint16_t access_level, uint32_t sessionId, std::weak_ptr<CMapClient> client) {
    std::promise<Entity> promise;
    std::future result = promise.get_future();

    add_task([charId, access_level, sessionId, client, promise = std::move(promise)](EntitySystem& self) mutable {
        using namespace Component;
        auto conn = Core::connectionPool.getConnection<Core::Osirose>();
        Core::CharacterTable characters{};
        Core::InventoryTable inventoryTable{};

        auto charRes = conn(sqlpp::select(sqlpp::all_of(characters))
                              .from(characters).where(characters.id == charId));

        if (charRes.empty()) {
            promise.set_value(entt::null);
            return;
        }
        const auto& charRow = charRes.front();

        auto entity = self.registry_.create();

        self.registry_.emplace<BasicInfo>(
            entity,
            std::string{charRow.name}, // name
            static_cast<uint16_t>(self.idManager.get_free_id()), // map id
            static_cast<uint32_t>(sessionId), // session id
            Teams::player, // team id: again on every map join
            static_cast<uint16_t>(charRow.job.value_or(0)), // job
            static_cast<uint32_t>(charRow.statPoints), // stat points
            static_cast<uint32_t>(charRow.skillPoints), // skill points
            static_cast<uint16_t>(charRow.pkFlag), // pk flag
            static_cast<uint8_t>(charRow.stone), // stone
            static_cast<uint32_t>(charId) // char id
        );

        self.registry_.emplace<Client>(
            entity,
            client, // cmapclient
            access_level // access level
        );

        self.registry_.emplace<ComputedValues>(entity);
        self.registry_.emplace<Account>(entity, static_cast<uint32_t>(charRow.userid));

        auto& faction = self.registry_.emplace<Faction>(
            entity,
            static_cast<uint8_t>(charRow.factionid), // id
            static_cast<uint8_t>(charRow.factionRank), // rank
            static_cast<uint8_t>(charRow.fame) // fame
        );
        faction.factionFame[0] = charRow.factionFame1;
        faction.factionFame[1] = charRow.factionFame2;
        faction.points = {static_cast<uint16_t>(charRow.factionPoints1), static_cast<uint16_t>(charRow.factionPoints2),
                          static_cast<uint16_t>(charRow.factionPoints3), static_cast<uint16_t>(charRow.factionPoints4),
                          static_cast<uint16_t>(charRow.factionPoints5), static_cast<uint16_t>(charRow.factionPoints6),
                          static_cast<uint16_t>(charRow.factionPoints7), static_cast<uint16_t>(charRow.factionPoints8),
                          static_cast<uint16_t>(charRow.factionPoints9), static_cast<uint16_t>(charRow.factionPoints10)};

        self.registry_.emplace<CharacterGraphics>(
            entity,
            static_cast<uint8_t>(charRow.face), // face
            static_cast<uint8_t>(charRow.hair), // hair
            static_cast<uint8_t>(charRow.race) // race
        );

        self.registry_.emplace<Guild>(
            entity,
            static_cast<uint32_t>(charRow.clanid), // id
            static_cast<int32_t>(charRow.clanContribution), // contribution
            static_cast<uint8_t>(charRow.clanRank) // rank
        );

        self.registry_.emplace<Hotbar>(entity, Hotbars::load(conn.get(), charId));
        auto& quests = self.registry_.emplace<Quests>(entity, QuestLog::load(conn.get(), charId));
        // A limit made shorter since: it runs out no later than now plus it.
        QuestLog::clamp_expiries(quests, self.game_data().quests, self.get_world_time());

        auto invRes =
          conn(sqlpp::select(sqlpp::all_of(inventoryTable)).from(inventoryTable)
            .where(inventoryTable.charId == charId and
               (inventoryTable.storageType == "inventory" or inventoryTable.storageType == "wishlist")));

        auto& wishlist = self.registry_.emplace<Wishlist>(entity);
        auto& inventory = self.registry_.emplace<Inventory>(entity);
        inventory.zuly = charRow.zuly;
        for (const auto& row : invRes) {
            const bool is_inventory = row.storageType == "inventory";
            const auto maxItems = is_inventory ? RoseCommon::MAX_ITEMS : RoseCommon::MAX_WISHLIST;
            if (row.slot >= maxItems) {
                continue;
            }
            Item item;
            item.isCreated = false;
            item.life = static_cast<uint16_t>(row.life);
            item.hasSocket = row.socket;
            item.isAppraised = row.appraised != 0;
            item.durability = row.durability;
            item.refine = row.refine;
            item.count = row.amount;
            item.gemOpt = row.gemOpt;
            item.price = row.price;
            item.is_zuly = false;
            auto to_emplace = self.load_item(row.itemtype, row.itemid, item);
            if (is_inventory) {
                inventory.items[row.slot] = to_emplace;
            } else {
                wishlist.items[row.slot] = to_emplace;
            }
        }

        self.registry_.emplace<Level>(
            entity,
            static_cast<uint16_t>(charRow.level), // level
            static_cast<uint64_t>(charRow.exp), // xp
            static_cast<uint64_t>(charRow.penaltyExp.value_or(0)) // penalty xp
        );

        self.registry_.emplace<Life>(
            entity,
            static_cast<int32_t>(charRow.currentHp <= 0 ? charRow.maxHp / 3 : charRow.currentHp), // current hp
            static_cast<int32_t>(charRow.maxHp) // max hp
        );

        self.registry_.emplace<Magic>(
            entity,
            static_cast<int32_t>(charRow.currentMp <= 0 ? charRow.maxMp / 3 : charRow.currentMp), // current mp
            static_cast<int32_t>(charRow.maxMp) // max mp
        );

        self.registry_.emplace<Position>(
            entity,
            static_cast<float>(charRow.x), // x
            static_cast<float>(charRow.y), // y
            static_cast<uint16_t>(0), // z
            static_cast<uint16_t>(charRow.reviveMap), // spawn point
            static_cast<uint16_t>(charRow.map) // map
        );
        // In nobody's view until its client asks for the map.
        self.out_of_view(entity);
        if (charRow.reviveX && charRow.reviveY) {
            self.registry_.emplace<RevivePoint>(entity, static_cast<float>(*charRow.reviveX), static_cast<float>(*charRow.reviveY));
        }
        if (charRow.mutedUntil && *charRow.mutedUntil > std::chrono::system_clock::now()) {
            self.registry_.emplace<Muted>(entity, std::chrono::time_point_cast<std::chrono::system_clock::duration>(*charRow.mutedUntil));
        }

        const auto& data = *self.registry_.ctx<std::shared_ptr<const GameData>>();
        const auto& skills = self.registry_.emplace<Skills>(entity, Skillset::place(Skillset::load(conn.get(), charId), data));
        self.registry_.emplace<Passives>(entity, Passive::of(skills, data));

        self.registry_.emplace<Stamina>(
            entity,
            static_cast<uint16_t>(charRow.stamina), // current stamina
            static_cast<uint16_t>(charRow.stamina) // max stamina
        );

        self.registry_.emplace<Stats>(
            entity,
            static_cast<uint16_t>(charRow.str), //  str
            static_cast<uint16_t>(charRow.dex), // dex
            static_cast<uint16_t>(charRow.int_), // intel
            static_cast<uint16_t>(charRow.con), // concentration
            static_cast<uint16_t>(charRow.charm), // charm
            static_cast<uint16_t>(charRow.sense), // sense
            static_cast<uint8_t>(100), // body size
            static_cast<uint8_t>(100) // head size
        );

        self.registry_.emplace<StatusEffects>(entity);
        Battle::refresh(self.registry_, entity);

        promise.set_value(entity);
    });
    return result;
}

void EntitySystem::save_character(Entity character) {
    add_task([character](EntitySystem& self) {
        auto conn = Core::connectionPool.getConnection<Core::Osirose>();
        Core::CharacterTable characters{};
        Core::InventoryTable inventory{};
        using namespace Component;

        const auto& basicInfo = self.get_component<BasicInfo>(character);
        const auto& faction = self.get_component<Faction>(character);
        const auto& characterGraphics = self.get_component<CharacterGraphics>(character);
        Hotbars::save(conn.get(), basicInfo.charId, self.get_component<Hotbar>(character).items);
        QuestLog::save(conn.get(), basicInfo.charId, self.get_component<Quests>(character));
        const auto& inv = self.get_component<Inventory>(character);
        const auto& level = self.get_component<Level>(character);
        const auto& life = self.get_component<Life>(character);
        const auto& magic = self.get_component<Magic>(character);
        const auto& pos = self.get_component<Position>(character);
        const auto* revive = self.registry_.try_get<RevivePoint>(character);
        const auto* muted = self.registry_.try_get<Muted>(character);
        Skillset::save(conn.get(), basicInfo.charId, self.get_component<Skills>(character));
        const auto& stamina = self.get_component<Stamina>(character);
        const auto& stats = self.get_component<Stats>(character);

        conn(sqlpp::update(characters).where(characters.id == basicInfo.charId).set(
            characters.name = basicInfo.name,
            characters.job = basicInfo.job,
            characters.statPoints = basicInfo.statPoints,
            characters.skillPoints = basicInfo.skillPoints,
            characters.pkFlag = basicInfo.pkFlag,
            characters.stone = basicInfo.stone,
            characters.factionid = faction.id,
            characters.factionRank = faction.rank,
            characters.fame = faction.fame,
            characters.factionFame1 = faction.factionFame[0],
            characters.factionFame2 = faction.factionFame[1],
            characters.factionPoints1 = faction.points[0],
            characters.factionPoints2 = faction.points[1],
            characters.factionPoints3 = faction.points[2],
            characters.factionPoints4 = faction.points[3],
            characters.factionPoints5 = faction.points[4],
            characters.factionPoints6 = faction.points[5],
            characters.factionPoints7 = faction.points[6],
            characters.factionPoints8 = faction.points[7],
            characters.factionPoints9 = faction.points[8],
            characters.factionPoints10 = faction.points[9],
            characters.face = characterGraphics.face,
            characters.hair = characterGraphics.hair,
            characters.race = characterGraphics.race,
            characters.exp = level.xp,
            characters.zuly = inv.zuly,
            characters.level = level.level,
            characters.penaltyExp = level.penaltyXp,
            characters.currentHp = life.hp,
            characters.maxHp = life.maxHp,
            characters.currentMp = magic.mp,
            characters.maxMp = magic.maxMp,
            characters.x = pos.x,
            characters.y = pos.y,
            characters.reviveMap = pos.spawn,
            characters.reviveX = revive ? std::optional<float>{revive->x} : std::nullopt,
            characters.reviveY = revive ? std::optional<float>{revive->y} : std::nullopt,
            characters.mutedUntil = muted ? std::optional{std::chrono::floor<std::chrono::seconds>(muted->until)} : std::nullopt,
            characters.map = pos.map,
            characters.stamina = stamina.stamina,
            characters.str = stats.str,
            characters.dex = stats.dex,
            characters.int_ = stats.int_,
            characters.con = stats.con,
            characters.charm = stats.charm,
            characters.sense = stats.sense
        ));

        Items::save_bank(self, character);
        Items::save_wishlist(conn.get(), basicInfo.charId, Items::wishes(self.registry_, self.get_component<Wishlist>(character)));

        // The bag's rows only: the wishlist's are saved above.
        auto invRes = conn(sqlpp::select(sqlpp::all_of(inventory)).from(inventory)
                .where(inventory.charId == basicInfo.charId and inventory.storageType == "inventory"));
        std::vector<size_t> to_delete;
        std::vector<size_t> to_add;
        std::set<size_t> modified;
        std::vector<size_t> to_update;

        for (const auto& row : invRes) {
            if (row.slot >= RoseCommon::MAX_ITEMS) {
                to_delete.push_back(row.slot);
            } else if (inv.items[row.slot] == entt::null) {
                to_delete.push_back(row.slot);
            } else {
                const auto& item = self.get_component<Component::Item>(inv.items[row.slot]);
                const auto& itemDef = self.get_component<RoseCommon::ItemDef>(inv.items[row.slot]);
                if (itemDef.type != static_cast<uint32_t>(row.itemtype)
                    || itemDef.id != static_cast<uint32_t>(row.itemid)
                    || item.count != static_cast<uint32_t>(row.amount)
                    || item.refine != static_cast<uint32_t>(row.refine)
                    || item.gemOpt != static_cast<uint32_t>(row.gemOpt)
                    || item.hasSocket != static_cast<uint32_t>(row.socket)
                    || item.durability != static_cast<uint32_t>(row.durability)
                    || item.life != static_cast<uint32_t>(row.life)
                    || item.isAppraised != (row.appraised != 0)) {
                    to_update.push_back(row.slot);
                }
            }
            modified.insert(row.slot);
        }

        for (const auto [i, it] : Core::enumerate(inv.items)) {
            if (it != entt::null && modified.find(i) == modified.end()) {
                to_add.push_back(i);
            }
        }

        for (const auto it : to_delete) {
            conn(sqlpp::delete_from(inventory).where(inventory.charId == basicInfo.charId and inventory.slot == it and
                                                     inventory.storageType == "inventory"));
        }
        for (const auto it : to_update) {
            const auto& item = self.get_component<Component::Item>(inv.items[it]);
            const auto& itemDef = self.get_component<RoseCommon::ItemDef>(inv.items[it]);
            conn(sqlpp::update(inventory).set(
                inventory.itemid = itemDef.id,
                inventory.itemtype = static_cast<int>(itemDef.type),
                inventory.amount = item.count,
                inventory.durability = item.durability,
                inventory.refine = item.refine,
                inventory.gemOpt = item.gemOpt,
                inventory.socket = static_cast<int>(item.hasSocket),
                inventory.life = item.life,
                inventory.appraised = item.isAppraised ? 1 : 0
            ).where(inventory.charId == basicInfo.charId and inventory.slot == it and inventory.storageType == "inventory"));
        }
        for (const auto it : to_add) {
            const auto& item = self.get_component<Component::Item>(inv.items[it]);
            const auto& itemDef = self.get_component<RoseCommon::ItemDef>(inv.items[it]);
            conn(sqlpp::insert_into(inventory).set(
                inventory.itemid = itemDef.id,
                inventory.itemtype = static_cast<int>(itemDef.type),
                inventory.amount = item.count,
                inventory.durability = item.durability,
                inventory.refine = item.refine,
                inventory.gemOpt = item.gemOpt,
                inventory.socket = static_cast<int>(item.hasSocket),
                inventory.life = item.life,
                inventory.appraised = item.isAppraised ? 1 : 0,
                inventory.slot = it,
                inventory.charId = basicInfo.charId
            ));
        }
    });
}

Entity EntitySystem::create_item(uint8_t type, uint16_t id, uint32_t count, uint8_t itemRefine, uint8_t itemDura, uint8_t itemSocket) {
    using namespace Component;

    const auto* def = game_data().item(type, id);
    if (!def) {
        logger->warn("No item {} {} in the game data", type, id);
        return entt::null;
    }

    auto entity = registry_.create();

    registry_.emplace<Item>(
        entity,
        false, // is created
        false, // is zuly
        static_cast<uint16_t>(1000), // life
        static_cast<uint8_t>(itemDura < 40 ? 40 : std::min(int(itemDura), 120)), // durability
        (itemSocket > 0), // has socket
        false, // is appraised
        static_cast<uint8_t>(std::min(int(itemRefine), 9)), // refine
        static_cast<uint32_t>(count), // count
        static_cast<uint16_t>(0), // gem opt
        static_cast<uint32_t>(1000) // price
    );

    registry_.emplace<RoseCommon::ItemDef>(entity, *def);

    auto& lua = registry_.emplace<ItemLua>(entity);
    lua.api = lua_loader.get_lua_item(type, id);
    if (const auto tmp = lua.api.lock(); tmp) {
        tmp->on_init();
    }

    return entity;
}

Entity EntitySystem::create_zuly(int64_t zuly) {
    using namespace Component;
    auto entity = registry_.create();

    registry_.emplace<Item>(
        entity,
        false, // is created
        true, // is zuly
        static_cast<uint16_t>(0), // life
        static_cast<uint8_t>(0), // durability
        false, // has socket
        true, // is appraised
        static_cast<uint8_t>(0), // refine
        static_cast<uint32_t>(zuly), // count
        static_cast<uint16_t>(0), // gem opt
        static_cast<uint32_t>(0) // price
    );

    return entity;
}

Entity EntitySystem::load_item(uint8_t type, uint16_t id, Component::Item item) {
    auto entity = create_item(type, id);
    if (entity == entt::null) {
        return entt::null;
    }
    registry_.replace<Component::Item>(entity, item);
    return entity;
}

void EntitySystem::save_item([[maybe_unused]] Entity item, [[maybe_unused]] Entity owner) const {

}

Entity EntitySystem::create_event_object(uint16_t map_id, const GameData::EventObject& row) {
    auto entity = registry_.create();
    const auto id = idManager.get_free_id();
    auto& info = registry_.emplace<Component::BasicInfo>(entity);
    info.id = static_cast<uint16_t>(id);
    info.tag = static_cast<uint32_t>(id);
    registry_.emplace<Component::EventObject>(entity, row.block_x, row.block_y, row.event_id);
    registry_.emplace<Component::Position>(entity, row.x, row.y, uint16_t{0}, uint16_t{0}, map_id);
    return entity;
}

Entity EntitySystem::create_npc(int quest_id, int npc_id, int map_id, float x, float y, float z, float angle) {
    logger->trace("EntitySystem::create_npc");
    using namespace Component;

    auto entity = registry_.create();

    const auto id = idManager.get_free_id();
    registry_.emplace<BasicInfo>(
        entity,
        "", // name
        static_cast<uint16_t>(id), // map id
        static_cast<uint32_t>(id), // world id
        Teams::npc, // team id
        static_cast<uint16_t>(0), // job
        static_cast<uint32_t>(0), // stat points
        static_cast<uint32_t>(0), // skill points
        static_cast<uint16_t>(0), // pk flag
        static_cast<uint8_t>(0), // stone
        static_cast<uint32_t>(0) // char id
    );

    auto ptr = lua_loader.get_data(npc_id);
    auto data = ptr.lock();
    if(!data)
        logger->warn("EntitySystem::create_mob unable to get npc data for {}", npc_id);

    registry_.emplace<ComputedValues>(
        entity,
        RoseCommon::Command::STOP, // command
        RoseCommon::MoveMode::WALK, // move mode
        static_cast<uint16_t>(0) // run speed
    );

    const auto& level = registry_.emplace<Level>(
        entity,
        static_cast<uint16_t>(data && data->get_level() > 0 ? data->get_level() : 1), // current level,
        static_cast<uint64_t>(0), // xp
        static_cast<uint64_t>(0) // penalty xp
    );

    const auto temp_hp = data ? data->get_hp() : 1;
    registry_.emplace<Life>(
        entity,
        temp_hp * level.level, // current hp
        temp_hp * level.level // max hp
    );

    registry_.emplace<Npc>(
        entity,
        static_cast<uint16_t>(npc_id), // id
        static_cast<uint16_t>(quest_id), // quest id
        angle, // angle
        static_cast<uint16_t>(QuestObjects::npc_var(registry_, static_cast<uint16_t>(npc_id), 0)) // event status
    );

    registry_.emplace<Position>(
        entity,
        x * 100.f, // x
        y * 100.f, // y
        static_cast<uint16_t>(z), // z
        static_cast<uint16_t>(0), // spawn point
        static_cast<uint16_t>(map_id) // map
    );

    // TODO: add lua

    return entity;
}

Entity EntitySystem::create_warpgate([[maybe_unused]] std::string alias,
    int id, int dest_map_id, float dest_x, float dest_y, float dest_z,
    float min_x, float min_y, float min_z,
    float max_x, float max_y, float max_z) {
    logger->trace("EntitySystem::create_warpgate");
    using namespace Component;

    auto entity = registry_.create();

    registry_.emplace<Warpgate>(
        entity,
        static_cast<int16_t>(id), // id
        min_x * 100.f, // min x
        min_y * 100.f, // min y
        static_cast<float>(min_z), // min z
        max_x * 100.f, // max x
        max_y * 100.f, // max y
        static_cast<float>(max_z), // max z
        static_cast<uint16_t>(dest_map_id) // destination map
    );

    registry_.emplace<Destination>(
        entity,
        dest_x * 100.f, // x
        dest_y * 100.f, // y
        static_cast<int16_t>(dest_z * 100), // z
        static_cast<uint16_t>(0) // distance
    );

    // TODO: add lua

    return entity;
}

Entity EntitySystem::create_spawner([[maybe_unused]] std::string alias,
        int mob_id, int mob_count, int limit, int interval, int range, int map_id, float x, float y, float z) {
    logger->trace("EntitySystem::create_spawner");
    using namespace Component;

    auto entity = registry_.create();

    auto& spawner = registry_.emplace<Spawner>(
        entity,
        mob_id, // mob id
        mob_count, // mob count
        limit, // mob limit
        std::chrono::seconds(interval), // spawn interval
        range * 100, // range
        std::vector<Entity>{} // current spawned mobs
    );

    spawner.mobs.reserve(mob_count);

    registry_.emplace<Position>(
        entity,
        x * 100.f, // x
        y * 100.f, // y
        static_cast<uint16_t>(z * 100), // z
        static_cast<uint16_t>(0), // spawn point
        static_cast<uint16_t>(map_id) // map id
    );

    spawner.callback = add_recurrent_timer(spawner.interval, [entity](EntitySystem& self) {
        if(self.is_loading() || self.registry_.all_of<RegenOff>(entity)) return;
        auto& spawner = self.get_component<Spawner>(entity);
        if (spawner.mobs.size() < static_cast<size_t>(spawner.max_mobs)) {
            int number = Core::Random::getInstance().get_uniform(0, std::min(static_cast<size_t>(spawner.max_once), spawner.max_mobs - spawner.mobs.size()));
            for (int i = 0; i < number; ++i) {
                const auto mob = self.create_mob(entity);
                spawner.mobs.push_back(mob);
                self.send_nearby_except_me(entity, CMapClient::create_srv_mob_char(self, mob));
                self.awaken(mob);
            }
        }
    });

    // TODO: add lua

    return entity;
}

Entity EntitySystem::create_player_spawn(Component::PlayerSpawn::Type type, int map_id, float x, float y) {
    logger->trace("EntitySystem::create_player_spawn");
    using namespace Component;

    auto entity = registry_.create();

    registry_.emplace<PlayerSpawn>(
        entity,
        type // player spawn type
    );

    registry_.emplace<Position>(
        entity,
        x * 100.f, // x
        y * 100.f, // y
        static_cast<uint16_t>(0), // we don't care about Z for now
        static_cast<uint16_t>(0), // spawn point
        static_cast<uint16_t>(map_id) // map id
    );

    return entity;
}

Entity EntitySystem::create_mob(Entity spawner) {
    const auto& spawn = get_component<Component::Spawner>(spawner);
    const auto& spos = get_component<Component::Position>(spawner);
    auto [x, y] = Core::Random::getInstance().random_in_circle(spos.x, spos.y, static_cast<float>(spawn.range));
    const auto entity = create_mob(static_cast<uint16_t>(spawn.mob_id), spos.map, x, y, spos.z);
    registry_.emplace<Component::Owner>(entity, spawner);
    return entity;
}

Entity EntitySystem::spawn_mob(uint16_t mob_id, uint16_t map, float x, float y,
                              const std::function<void(Registry&, Entity)>& prepare) {
    if (lua_loader.get_data(mob_id).expired()) return entt::null;
    const auto entity = create_mob(mob_id, map, x, y, 0);
    if (prepare) prepare(registry_, entity);
    send_nearby_except_me(entity, CMapClient::create_srv_mob_char(*this, entity));
    awaken(entity);
    return entity;
}

void EntitySystem::awaken(Entity mob) {
    const auto* lua = registry_.try_get<Component::NpcLua>(mob);
    const auto data = lua ? lua->data.lock() : nullptr;
    if (!data) return;
    Systems::Ai::awaken(registry_, mob, static_cast<uint16_t>(data->get_ai_type()), Systems::Ai::Clock::now(),
                        Battle::dice());
}

Entity EntitySystem::create_mob(uint16_t mob_id, uint16_t map, float x, float y, uint16_t z) {
    using namespace Component;

    auto entity = registry_.create();

    auto ptr = lua_loader.get_data(mob_id);
    auto data = ptr.lock();
    if(!data)
        logger->warn("EntitySystem::create_mob unable to get mob data for {}", mob_id);

    const auto id = idManager.get_free_id();
    registry_.emplace<BasicInfo>(
        entity,
        "", // name
        static_cast<uint16_t>(id), // map id
        static_cast<uint32_t>(id), // world id
        Teams::monster, // team id
        static_cast<uint16_t>(0), // job
        static_cast<uint32_t>(0), // stat points
        static_cast<uint32_t>(0), // skill points
        static_cast<uint16_t>(0), // pk flag
        static_cast<uint8_t>(0), // stone
        static_cast<uint32_t>(0) // char id
    );

    const auto& level = registry_.emplace<Level>(
        entity,
        static_cast<uint16_t>(data && data->get_level() > 0 ? data->get_level() : 1), // level
        static_cast<uint64_t>(0), // xp
        static_cast<uint64_t>(0) // penalty xp
    );

    registry_.emplace<Position>(
        entity,
        x, // x
        y, // y
        z, // z
        static_cast<uint16_t>(0), // spawn
        map // map
    );

    registry_.emplace<ComputedValues>(
        entity,
        RoseCommon::Command::STOP, // command
        RoseCommon::MoveMode::WALK, // move mode
        static_cast<uint16_t>(data ? data->get_run_speed() : 0), // run speed
        static_cast<uint16_t>(data ? data->get_attack_spd() : 0) // attack speed
    );

    if (data) {
        registry_.get<ComputedValues>(entity).attackRange = Battle::scaled_range(
            static_cast<uint16_t>(data->get_attack_range()), static_cast<uint16_t>(data->get_scale()));
    }

    auto temp_hp = data ? data->get_hp() : 1;
    registry_.emplace<Life>(
        entity,
        temp_hp * level.level, // current life
        temp_hp * level.level // max life
    );

    registry_.emplace<Magic>(
        entity,
        static_cast<int32_t>(0), // current mp
        static_cast<int32_t>(0) // max mp
    );

    if (data) {
        registry_.emplace<Component::BattleStats>(entity, Battle::monster({level.level, data->get_attack(), data->get_hit(),
            data->get_def(), data->get_res(), data->get_avoid(), data->get_is_magic_damage() != 0}));
    }

    registry_.emplace<Mob>(
        entity,
        mob_id, // id
        static_cast<uint16_t>(0) // quest
    );
    registry_.emplace<Home>(entity, x, y);
    registry_.emplace<Component::Pace>(entity, static_cast<uint16_t>(data ? data->get_walk_speed() : 0),
                                       static_cast<uint16_t>(data ? data->get_run_speed() : 0));

    auto& lua = registry_.emplace<NpcLua>(entity);
    lua.api = lua_loader.get_lua_npc(mob_id);
    lua.data = ptr;

    return entity;
}

void EntitySystem::send_to_maps(const RoseCommon::CRosePacket& packet, const std::vector<uint16_t>& maps) const {
    if (!server) return;  // made without one (the tests)
    server->send_to_maps(packet, maps, 0);
}

void EntitySystem::send_to_char_server(const RoseCommon::CRosePacket& packet, uint32_t originator) const {
    if (!server) return;  // made without one (the tests)
    server->send_to_maps(packet, {0}, originator);
}

void EntitySystem::send_to_chars(const RoseCommon::CRosePacket& packet, const std::vector<std::string>& chars) const {
    if (!server) return;  // made without one (the tests)
    server->send_to_chars(packet, chars);
}
