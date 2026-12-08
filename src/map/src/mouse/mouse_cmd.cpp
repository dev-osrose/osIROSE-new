#include "mouse/mouse_cmd.h"
#include "riding/riding.h"
#include "riding/two_seats.h"

#include "logconsole.h"
#include "entity_system.h"

#include "srv_mouse_cmd.h"
#include "systems/movement.h"

#include "components/basic_info.h"
#include "components/destination.h"
#include "components/position.h"
#include "components/target.h"

#include <cmath>

using namespace RoseCommon;
using namespace RoseCommon::Packet;

void Mouse::mouse_cmd(EntitySystem& entitySystem, Entity entity, const CliMouseCmd& packet) {
    auto logger = Core::CLog::GetLogger(Core::log_type::GENERAL).lock();
    logger->trace("Mouse::mouse_cmd");
    logger->trace("entity {}, target {} x {} y {}", entity, packet.get_targetId(), packet.get_x(), packet.get_y());
    if (!std::isfinite(packet.get_x()) || !std::isfinite(packet.get_y())) return;
    // A cart run dry goes nowhere, nor does a guest by itself.
    if (Riding::out_of_fuel(entitySystem.registry(), entity) || Riding::passenger(entitySystem.registry(), entity)) return;
    const auto& basicInfo = entitySystem.get_component<Component::BasicInfo>(entity);
    const auto& pos = entitySystem.get_component<Component::Position>(entity);
    auto& dest = entitySystem.add_or_replace_component<Component::Destination>(entity);

    dest.x = packet.get_x();
    dest.y = packet.get_y();
    dest.z = 0;

    const float dx = pos.x - dest.x;
    const float dy = pos.y - dest.y;
    dest.dist = std::sqrt(dx * dx + dy * dy);
    
    if (packet.get_targetId()) {
        // Only something in view: its client knows of nothing further off.
        Entity t = entitySystem.get_entity_in_view(entity, packet.get_targetId());
        if (t != entt::null) {
            auto& target = entitySystem.add_or_replace_component<Component::Target>(entity);
            target.target = t;
        }
    } else {
        entitySystem.remove_component<Component::Target>(entity);
    }

    auto p = SrvMouseCmd::create(basicInfo.id);
    p.set_targetId(packet.get_targetId());
    p.set_x(packet.get_x());
    p.set_y(packet.get_y());
    entitySystem.send_nearby(entity, p);
}

void Mouse::stop_moving(EntitySystem& entitySystem, Entity entity, const CliStopMoving& packet) {
    auto logger = Core::CLog::GetLogger(Core::log_type::GENERAL).lock();
    logger->trace("Mouse::stop_moving");
    logger->trace("entity {}, x {} y {} z {}", entity, packet.get_x(), packet.get_y(), packet.get_z());
    if (!std::isfinite(packet.get_x()) || !std::isfinite(packet.get_y())) return;

    entitySystem.remove_component<Component::Destination>(entity);
    // The client's word for where it stopped, if that is about where the
    // server has it; otherwise it stays where the server has it. (This used
    // to take any place: a teleport.)
    if (Systems::believe_stop(entitySystem.registry(), entity, packet.get_x(), packet.get_y(), Systems::Clock::now())) {
        entitySystem.update_position(entity, packet.get_x(), packet.get_y());
    }
}
