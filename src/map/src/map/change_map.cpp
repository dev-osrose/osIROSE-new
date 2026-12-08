#include "map/change_map.h"
#include "riding/ride.h"

#include "logconsole.h"
#include "entity_system.h"
#include "cli_change_map_req.h"
#include "srv_change_map_reply.h"
#include "chat/whisper_chat.h"
#include "cmapclient.h"
#include "pk.h"
#include "combat/revive.h"
#include "quests/world.h"
#include "items/economy.h"

#include "components/basic_info.h"
#include "components/client.h"
#include "components/destination.h"
#include "components/level.h"
#include "components/life.h"
#include "components/magic.h"
#include "components/position.h"
#include "components/warpgate.h"
#include "isc_client_status.h"

#include <cmath>
#include <limits>

using namespace RoseCommon;
using namespace RoseCommon::Packet;

namespace {
// How near a gate a player walks through it (cm):
// well past lag, far short of a teleport across the map.
constexpr float gate_reach = 5000.f;
// The id of a gate from the Lua warp scripts, which give none yet.
constexpr int16_t unnumbered_gate = 0;
}  // namespace

void Map::change_map_request(EntitySystem& entitySystem, Entity entity, const CliChangeMapReq&) {
    auto logger = Core::CLog::GetLogger(Core::log_type::GENERAL).lock();
    logger->trace("Map::change_map_request");
    logger->trace("entity {}", entity);
    // A map that refuses the cart: off it, as the client does by itself.
    Riding::arrive(entitySystem.registry(), entity);
    // Revived onto this map from another: protected here.
    Battle::arrived(entitySystem.registry(), entity);
    // The map's join trigger: a team it gives is in the reply, anything it
    // sends comes after.
    QuestWorld::joined(entitySystem, entity);
    const auto& basicInfo = entitySystem.get_component<Component::BasicInfo>(entity);
    const auto& life = entitySystem.get_component<Component::Life>(entity);
    const auto& magic = entitySystem.get_component<Component::Magic>(entity);
    const auto& level = entitySystem.get_component<Component::Level>(entity);
    // force send the packet as the client isn't technically on the map yet
    auto reply = SrvChangeMapReply::create(basicInfo.id, life.hp, magic.mp, level.xp, level.penaltyXp,
                                           entitySystem.get_world_time(), basicInfo.teamId);
    reply.set_flags(Pk::flags(entitySystem.registry()));
    entitySystem.send_to(entity, reply, true);
    // The prices the client shows, and the economy version it trades with.
    entitySystem.send_to(entity, Items::global_vars(Pk::flags(entitySystem.registry())), true);
    if (const auto client_ptr = entitySystem.try_get_component<Component::Client>(entity)) {
        if (auto client = client_ptr->client.lock()) {
            client->set_on_map();
        }
    }
    Chat::send_whisper(entitySystem, entity, fmt::format("You are client {}", basicInfo.id));
    // Into view, both ways, once: loaded in or teleported, it was out of it;
    // a request again announces nothing. Only to those in
    // view themselves: one teleported too gets it at its own request.
    if (entitySystem.enter_view(entity)) {
        const auto me = CMapClient::create_srv_player_char(entitySystem, entity);
        for (auto other : entitySystem.get_nearby(entity)) {
            entitySystem.send_to(other, me);
            if (const auto client_ptr = entitySystem.try_get_component<Component::Client>(other)) {
                if (auto client = client_ptr->client.lock()) {
                    if (!client->is_on_map()) {
                        continue;
                    }
                }
            }
            entitySystem.send_to_entity(entity, other);
        }
    }
    entitySystem.send_to_char_server(IscClientStatus::create(basicInfo.id, IscClientStatus::CONNECTED), basicInfo.charId);
}

void Map::teleport_request(EntitySystem& entitySystem, Entity entity, const RoseCommon::Packet::CliTeleportReq& packet) {
    auto logger = Core::CLog::GetLogger(Core::log_type::GENERAL).lock();
    logger->trace("Map::teleport_request");
    const auto& pos = entitySystem.get_component<Component::Position>(entity);
    logger->trace("entity {} gate {} at ({},{}), server position ({},{})", entity, packet.get_id(), packet.get_x(),
                  packet.get_y(), pos.x, pos.y);
    // Only through the gate the client names, and only near it: the client
    // says where it stands, and the server's place counts too. (This used to
    // take whichever gate was nearest, from anywhere on the map.) Gates from
    // the Lua warp scripts have no id yet: for those, the nearest.
    const float said = std::hypot(packet.get_x() - pos.x, packet.get_y() - pos.y);
    if (!(said <= gate_reach)) return;
    Entity through = entt::null;
    float closest = gate_reach;
    for (const auto w : entitySystem.get_entities_with_components<Component::Warpgate, Component::Destination>()) {
        const auto& warp = entitySystem.get_component<Component::Warpgate>(w);
        if (warp.id != unnumbered_gate && warp.id != packet.get_id()) continue;
        if (const float distance = warp.distance_to(pos.x, pos.y); distance <= closest) {
            closest = distance;
            through = w;
        }
    }
    if (through == entt::null) return;
    const auto& warp = entitySystem.get_component<Component::Warpgate>(through);
    const auto& dest = entitySystem.get_component<Component::Destination>(through);
    entitySystem.teleport_entity(entity, dest.x, dest.y, warp.dest_map);
}
