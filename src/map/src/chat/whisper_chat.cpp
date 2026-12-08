#include "chat/whisper_chat.h"

#include "logconsole.h"
#include "entity_system.h"
#include "cli_whisper_chat.h"
#include "srv_whisper_chat.h"
#include "components/basic_info.h"
#include "chat_line.h"
#include "chat/muted.h"
#include "outbox.h"
#include "utils/transfer_to_char_server.h"

using namespace RoseCommon;
using namespace RoseCommon::Packet;

void Chat::whisper_chat(EntitySystem& entitySystem, Entity entity, const CliWhisperChat& packet) {
    auto logger = Core::CLog::GetLogger(Core::log_type::GENERAL).lock();
    logger->trace("Chat::whisper_chat()");
    logger->trace("entity {}, whisper to {} message {}", entity, packet.get_target(), packet.get_message());
    if (Chat::muted(entitySystem.registry(), entity)) return;
    const auto other = entitySystem.get_entity_from_name(packet.get_target());
    if (other == entt::null) {
        // On another map, or not online: the character server knows which.
        Utils::transfer_to_char_server(entitySystem, entity,
                                       CliWhisperChat::create(packet.get_target(), Chat::line(packet.get_message())));
        return;
    }
    const auto& basicInfo = entitySystem.get_component<Component::BasicInfo>(entity);
    entitySystem.registry().ctx<Outbox>().send(Outbox::To::Entity, other,
                                               SrvWhisperChat::create(basicInfo.name, Chat::line(packet.get_message())));
}

void Chat::whisper_chat_srv(EntitySystem& entitySystem, Entity entity, const SrvWhisperChat& packet) {
    auto logger = Core::CLog::GetLogger(Core::log_type::GENERAL).lock();
    logger->trace("Chat::whisper_chat_srv()");
    logger->trace("{} whispers to {} message {}", packet.get_sender(), entity, packet.get_message());

    entitySystem.send_to(entity, packet);
}

void Chat::send_whisper(EntitySystem& entitySystem, Entity entity, const std::string& msg) {
    auto logger = Core::CLog::GetLogger(Core::log_type::GENERAL).lock();
    logger->trace("Chat::send_whisper()");
    logger->trace("sending '{}' to {}", msg, entity);
    entitySystem.registry().ctx<Outbox>().send(Outbox::To::Entity, entity, SrvWhisperChat::create("SERVER", msg));
}
