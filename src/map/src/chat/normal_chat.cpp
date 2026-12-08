#include "chat/normal_chat.h"

#include "logconsole.h"
#include "entity_system.h"
#include "cli_normal_chat.h"
#include "srv_normal_chat.h"
#include "components/basic_info.h"
#include "chat_line.h"
#include "chat/muted.h"
#include "outbox.h"

#include "gm/commands.h"

using namespace RoseCommon;
using namespace RoseCommon::Packet;

void Chat::normal_chat(EntitySystem& entitySystem, Entity entity, const CliNormalChat& packet) {
    auto logger = Core::CLog::GetLogger(Core::log_type::GENERAL).lock();
    logger->trace("Chat::normal_chat()");
    logger->trace("entity {}, message {}", entity, packet.get_message());
    if (packet.get_message()[0] == '/') {
        // A player's command lines are dropped, never shown to others.
        Gm::execute(entitySystem, entity, packet.get_message());
    } else if (!Chat::muted(entitySystem.registry(), entity)) {
        const auto& basicInfo = entitySystem.get_component<Component::BasicInfo>(entity);
        entitySystem.registry().ctx<Outbox>().send(Outbox::To::Nearby, entity,
                                                   SrvNormalChat::create(basicInfo.id, Chat::line(packet.get_message())));
    }
}
