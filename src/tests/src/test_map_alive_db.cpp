#include "gtest/gtest.h"

#include "kit/fake_network.h"
#include "kit/test_kit.h"

#include "cli_alive.h"
#include "cmapclient.h"
#include "connection.h"
#include "logconsole.h"
#include "mysqlconnection.h"

#include <spdlog/sinks/ringbuffer_sink.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <thread>

// A map client in the world takes its own PAKCS_ALIVE: it refreshes the
// session (the database) and goes no further. Passed on to the entity system,
// which has no handler for it, it logged "Packet 0x500 not handled" every
// 270 s per player. Runs when OSIROSE_TEST_DB_HOST is set (see
// test_sql_injection_db.cpp); skipped otherwise.

namespace {
std::string env(const char* name, const char* fallback) {
  const char* value = std::getenv(name);
  return value ? value : fallback;
}

class MapAliveDb : public ::testing::Test {
 protected:
  void SetUp() override {
    if (!std::getenv("OSIROSE_TEST_DB_HOST")) GTEST_SKIP() << "OSIROSE_TEST_DB_HOST not set";
    Core::connectionPool.addConnector<Core::Osirose>(
        std::bind(Core::mysqlFactory, env("OSIROSE_TEST_DB_USER", "osirose"), env("OSIROSE_TEST_DB_PASS", "osirose"),
                  env("OSIROSE_TEST_DB_NAME", "osirose"), env("OSIROSE_TEST_DB_HOST", ""),
                  static_cast<unsigned short>(std::stoi(env("OSIROSE_TEST_DB_PORT", "3306")))));
    logger = Core::CLog::GetLogger(Core::log_type::NETWORK).lock();
    ASSERT_TRUE(logger);
    logger->sinks().push_back(lines);
    logger->set_level(spdlog::level::debug);
  }

  void TearDown() override {
    if (logger) std::erase(logger->sinks(), lines);
  }

  bool logged(const std::string& text) const {
    const auto all = lines->last_formatted();
    return std::any_of(all.begin(), all.end(), [&text](const auto& line) { return line.find(text) != std::string::npos; });
  }

  std::shared_ptr<spdlog::sinks::ringbuffer_sink_mt> lines = std::make_shared<spdlog::sinks::ringbuffer_sink_mt>(64);
  std::shared_ptr<spdlog::logger> logger;
};
}  // namespace

TEST_F(MapAliveDb, AnAliveInTheWorldGoesNoFurther) {
  auto socket = std::make_unique<FakeNetwork>();
  auto* network = socket.get();
  auto client = std::make_shared<CMapClient>(std::move(socket), std::shared_ptr<EntitySystem>(TestKit::entity_system()));
  client->set_on_map();
  network->deliver(RoseCommon::Packet::CliAlive::create());
  // The loggers are asynchronous: give the lines time to reach the sink.
  logger->flush();
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  ASSERT_TRUE(logged("new packet 0x500")) << "the ALIVE did not arrive";
  EXPECT_FALSE(logged("not handled"));
}
