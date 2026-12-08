#include "gtest/gtest.h"

#include "schema_version.h"

#include <filesystem>
#include <string>

// required_schema_version must follow schema/updates: a new update file
// without a bump would let servers start on a database that lacks it.
TEST(SchemaVersion, IsTheHighestUpdate) {
  uint32_t highest = 0;
  for (const auto& entry : std::filesystem::directory_iterator(SCHEMA_DIR "/updates")) {
    const auto name = entry.path().filename().string();
    if (entry.path().extension() == ".sql") highest = std::max<uint32_t>(highest, std::stoul(name.substr(0, 4)));
  }
  EXPECT_EQ(highest, Core::required_schema_version);
}
