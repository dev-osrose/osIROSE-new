#pragma once

#include "crosepacket.h"
#include "entity.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

// The packets systems want sent, kept in the registry's context. Systems only
// add to it; EntitySystem sends and clears it after each task.
struct Outbox {
  enum class To {
    Entity,          // the entity's own client
    Nearby,          // every client that sees the entity, its own too
    NearbyExceptMe,  // the same without the entity's own client
    Map,             // every client on the map
    Character,       // the named character, on whichever map it is (through char)
    CharServer,      // the character server, for the entity's character
    OtherMap,        // another map, through the character server
  };

  struct Message {
    To to;
    Entity entity;
    std::shared_ptr<const RoseCommon::CRosePacket> packet;
    std::string character;  // To::Character's
    uint16_t map = 0;       // To::OtherMap's
  };

  template <typename Packet>
  void send(To to, Entity entity, Packet&& packet) {
    messages.push_back({to, entity, std::make_shared<const std::decay_t<Packet>>(std::forward<Packet>(packet)), {}});
  }

  template <typename Packet>
  void send_to_character(std::string name, Packet&& packet) {
    messages.push_back({To::Character, entt::null,
                        std::make_shared<const std::decay_t<Packet>>(std::forward<Packet>(packet)), std::move(name)});
  }

  template <typename Packet>
  void send_to_map(uint16_t map, Packet&& packet) {
    messages.push_back({To::OtherMap, entt::null,
                        std::make_shared<const std::decay_t<Packet>>(std::forward<Packet>(packet)), {}, map});
  }

  // Closes `entity`'s client once the messages are sent: a kick.
  void close(Entity entity) { closing.push_back(entity); }

  std::vector<Message> messages;
  std::vector<Entity> closing;
};
