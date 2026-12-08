#include "gtest/gtest.h"

#include "srv_shop_list_reply.h"

#include <cstring>
#include <new>

// A packet's sub-type made without {} (a local, a list entry being filled
// in) starts zeroed, not with whatever was in memory before.

using RoseCommon::Packet::SrvShopListReply;

TEST(PacketDefaults, ASubTypeMadeWithoutBracesIsZeroed) {
  alignas(SrvShopListReply::ShopListItem) unsigned char memory[sizeof(SrvShopListReply::ShopListItem)];
  std::memset(memory, 0xff, sizeof(memory));
  auto* row = new (memory) SrvShopListReply::ShopListItem;
  EXPECT_EQ(0u, row->get_index());
  EXPECT_EQ(0u, row->get_price());
  row->~ShopListItem();
}
