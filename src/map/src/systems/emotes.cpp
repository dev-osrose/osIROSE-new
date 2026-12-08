#include "systems/emotes.h"

#include "components/basic_info.h"
#include "components/destination.h"
#include "components/target.h"
#include "outbox.h"
#include "srv_set_animation.h"

#include <algorithm>
#include <array>

namespace {
// The TYPE_MOTION rows a client sends: jump and air jump (15, 16) and the
// twelve emotion skills. Every client in view looks the motion up in its
// tables without a bounds check, so one bad id would crash all of them.
constexpr std::array<uint16_t, 14> emote_motions{15, 16, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 53};
// With this bit the avatar stops first; no client sets any other.
constexpr uint16_t stop_bit = 0x8000;
}  // namespace

void Systems::emote(Registry& registry, Entity entity, uint16_t motion, uint16_t value) {
  if (std::find(emote_motions.begin(), emote_motions.end(), motion) == emote_motions.end()) return;
  if (value & ~stop_bit) return;
  if (value & stop_bit) {
    registry.remove<Component::Destination>(entity);
    registry.remove<Component::Target>(entity);
  }
  auto packet = RoseCommon::Packet::SrvSetAnimation::create();
  packet.set_id(motion);
  packet.set_value(value);
  packet.set_object_id(registry.get<Component::BasicInfo>(entity).id);
  registry.ctx<Outbox>().send(Outbox::To::Nearby, entity, std::move(packet));
}
