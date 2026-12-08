#include "gtest/gtest.h"

#include "kit/test_kit.h"

#include "items/inventory.h"
#include "packetfactory.h"

#include <array>
#include <csignal>
#include <cstdio>
#include <random>
#include <vector>

// Random bodies for every packet type the map server hands to its
// EntitySystem: whatever a client sends, no handler may crash, read out of
// bounds or reach a missing component. The test build has
// _GLIBCXX_ASSERTIONS and EnTT's asserts on, so those abort instead of
// passing silently. An abort or a crash names the packet being handled.

namespace {
constexpr size_t buffer_size = 0x800;  // the network's receive buffer (MAX_PACKET_SIZE 0x7FF)

std::shared_ptr<const GameData> fuzz_data() {
  std::vector<RoseCommon::ItemDef> items;
  for (const auto type : {RoseCommon::ITEM_HELMET, RoseCommon::ITEM_ARMOR, RoseCommon::ITEM_WEAPON_R,
                          RoseCommon::ITEM_WEAPON_L, RoseCommon::ITEM_CONSUMABLE, RoseCommon::ITEM_ETC_GEM,
                          RoseCommon::ITEM_ETC, RoseCommon::ITEM_RIDING}) {
    for (uint16_t id = 1; id <= 3; ++id) {
      RoseCommon::ItemDef item;
      item.type = type;
      item.id = id;
      item.subtype = static_cast<uint16_t>(type == RoseCommon::ITEM_RIDING ? 551 + id : 100 * type + id);
      item.is_stackable = type >= RoseCommon::ITEM_CONSUMABLE && type <= RoseCommon::ITEM_ETC;
      items.push_back(item);
    }
  }
  return TestKit::game_data(items);
}

// A bag with something of each kind in it, and some equipped.
void fill_inventory(EntitySystem& es, Entity player) {
  size_t slot = 1;
  for (const auto& [key, def] : es.game_data().items) {
    if (slot >= RoseCommon::MAX_ITEMS) break;
    es.get_component<Component::Inventory>(player).items[slot] = es.create_item(key.first, key.second, 5);
    slot += 3;
  }
}

std::vector<uint8_t> packet(RoseCommon::ePacketType type, const std::vector<uint8_t>& body) {
  std::vector<uint8_t> buffer(buffer_size, 0);
  const auto size = static_cast<uint16_t>(6 + body.size());
  buffer[0] = size & 0xFF;
  buffer[1] = size >> 8;
  buffer[2] = static_cast<uint16_t>(type) & 0xFF;
  buffer[3] = static_cast<uint16_t>(type) >> 8;
  std::copy(body.begin(), body.end(), buffer.begin() + 6);
  return buffer;
}

// The packet being handled, kept for a crash's last words. Printing every
// packet instead wrote 94 MB to stderr, which a 4-core Windows runner took
// over 300 s to pass through ctest.
RoseCommon::ePacketType current_type{};
std::array<uint8_t, buffer_size> current_body{};
size_t current_size = 0;

extern "C" void name_the_packet(int signal) {
  static char line[2 * buffer_size + 32];
  int n = std::snprintf(line, sizeof line, "fuzz: crashed on 0x%04x ", static_cast<unsigned>(current_type));
  for (size_t i = 0; i < current_size && n + 3 < static_cast<int>(sizeof line); ++i) {
    n += std::snprintf(line + n, sizeof line - n, "%02x", current_body[i]);
  }
  std::fputs(line, stderr);
  std::fputc('\n', stderr);
  std::signal(signal, SIG_DFL);
  std::raise(signal);
}

// A random body: mostly short, sometimes all 0xFF or all 0, sometimes small
// bytes (ids and slots of what is there), sometimes long.
std::vector<uint8_t> random_body(std::mt19937& random) {
  const auto pick = random() % 10;
  const size_t length = pick == 0 ? random() % (buffer_size - 6) : random() % 48;
  std::vector<uint8_t> body(length);
  for (auto& b : body) {
    b = pick == 1 ? 0xFF : pick == 2 ? 0 : pick <= 5 ? static_cast<uint8_t>(random() % 16) : static_cast<uint8_t>(random());
  }
  return body;
}
}  // namespace

TEST(HandlerFuzz, NoClientPacketCrashesAHandler) {
  RoseCommon::register_recv_packets();
  RoseCommon::register_send_packets();
  auto es = TestKit::entity_system(fuzz_data());
  const auto player = TestKit::character(*es, 1);
  const auto other = TestKit::character(*es, 2, 520100, 520100);
  fill_inventory(*es, player);
  fill_inventory(*es, other);

  // The types the EntitySystem takes: those it accepts with an empty body.
  std::vector<RoseCommon::ePacketType> types;
  for (uint32_t t = 0; t <= 0xFFFF; ++t) {
    const auto type = static_cast<RoseCommon::ePacketType>(t);
    const auto empty = packet(type, {});
    if (es->dispatch_packet(player, RoseCommon::fetchPacket(empty.data()))) types.push_back(type);
  }
  ASSERT_GE(types.size(), 17u);

  std::signal(SIGABRT, name_the_packet);
  std::signal(SIGSEGV, name_the_packet);
  std::mt19937 random(2026);
  for (int round = 0; round < 3000; ++round) {
    for (const auto type : types) {
      const auto body = random_body(random);
      const auto buffer = packet(type, body);
      es->add_task([type, body](EntitySystem&) {
        current_type = type;
        current_size = body.size();
        std::copy(body.begin(), body.end(), current_body.begin());
      });
      es->dispatch_packet(round % 2 ? player : other, RoseCommon::fetchPacket(buffer.data()));
    }
  }
  es->add_task([](EntitySystem& self) { self.stop(); });
  es->run();
  std::signal(SIGABRT, SIG_DFL);
  std::signal(SIGSEGV, SIG_DFL);

  EXPECT_TRUE(es->registry().valid(player));
  EXPECT_TRUE(es->registry().valid(other));
}

// A packet for an entity that is gone (a client logging out, or not yet on
// the map) reaches no handler.
TEST(HandlerFuzz, APacketForAGoneEntityReachesNoHandler) {
  RoseCommon::register_recv_packets();
  RoseCommon::register_send_packets();
  auto es = TestKit::entity_system(fuzz_data());
  const auto gone = TestKit::character(*es, 1);
  es->registry().destroy(gone);

  const auto stats = packet(RoseCommon::ePacketType::PAKCS_STAT_ADD_REQ, {0});
  es->dispatch_packet(gone, RoseCommon::fetchPacket(stats.data()));
  const auto emote = packet(RoseCommon::ePacketType::PAKCS_SET_ANIMATION, {21, 0, 1, 0});
  es->dispatch_packet(entt::null, RoseCommon::fetchPacket(emote.data()));
  es->add_task([](EntitySystem& self) { self.stop(); });
  es->run();

  EXPECT_TRUE(es->registry().ctx<Outbox>().messages.empty());
}
