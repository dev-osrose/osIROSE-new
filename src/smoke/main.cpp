// The smoke test's client: logs in with a one-time token
// (LoginServer --make_token), picks or creates a character, enters the map and
// checks that an emote comes back. Exit 0 when all of it worked, 1 otherwise,
// with the step that failed on stderr. Only "the servers are up and a client
// gets in"; playing is the public client's job.

#include "connection.h"

#include "cli_change_map_req.h"
#include "cli_channel_list_req.h"
#include "cli_char_list_req.h"
#include "cli_create_char_req.h"
#include "cli_join_server_token_req.h"
#include "cli_login_token_req.h"
#include "cli_select_char_req.h"
#include "cli_set_animation.h"
#include "cli_srv_select_req.h"
#include "srv_change_map_reply.h"
#include "srv_channel_list_reply.h"
#include "srv_char_list_reply.h"
#include "srv_create_char_reply.h"
#include "srv_join_server_reply.h"
#include "srv_login_reply.h"
#include "srv_select_char_reply.h"
#include "srv_set_animation.h"
#include "srv_srv_select_reply.h"
#include "srv_switch_server.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <thread>

using namespace RoseCommon::Packet;

namespace {
std::atomic<const char*> step{"start"};

void check(bool ok, const char* what) {
  if (!ok) throw std::runtime_error(what);
}

int run(const std::string& host, uint16_t port, const std::string& token, const std::string& name) {
  step = "login";
  Connection login{host, port};
  login.send(CliLoginTokenReq::create(token));
  const auto servers = login.expect<SrvLoginReply>();
  check(servers.get_result() == SrvLoginReply::OK, "the login server refused the token");
  check(!servers.get_serversInfo().empty(), "the login server lists no character server");
  const auto server_id = servers.get_serversInfo().front().get_id();
  login.send(CliChannelListReq::create(server_id));
  const auto channels = login.expect<SrvChannelListReply>().get_channels();
  check(!channels.empty(), "the character server has no channel (no map server)");
  login.send(CliSrvSelectReq::create(server_id, channels.front().get_id()));
  const auto selected = login.expect<SrvSrvSelectReply>();
  check(selected.get_result() == SrvSrvSelectReply::OK, "the login server refused the server selection");

  step = "character";
  Connection character{selected.get_ip(), selected.get_port()};
  character.send(CliJoinServerTokenReq::create(selected.get_sessionId(), token));
  check(character.expect<SrvJoinServerReply>().get_result() == SrvJoinServerReply::OK,
        "the character server refused the session");
  character.send(CliCharListReq::create());
  auto list = character.expect<SrvCharListReply>().get_characters();
  if (list.empty()) {
    character.send(CliCreateCharReq::create(0, 0, 0, 1, 0, 0, name));  // looks the create screen offers
    check(character.expect<SrvCreateCharReply>().get_result() == SrvCreateCharReply::OK,
          "the character server did not create the character");
    character.send(CliCharListReq::create());
    list = character.expect<SrvCharListReply>().get_characters();
    check(!list.empty(), "the new character is not in the list");
  }
  character.send(CliSelectCharReq::create(0, 0, 0, list.front().get_name()));
  const auto map_server = character.expect<SrvSwitchServer>();

  step = "map";
  Connection map{map_server.get_ip(), map_server.get_port()};
  map.send(CliJoinServerTokenReq::create(map_server.get_sessionId(), token));
  check(map.expect<SrvJoinServerReply>().get_result() == SrvJoinServerReply::OK, "the map server refused the session");
  map.expect<SrvSelectCharReply>();
  map.send(CliChangeMapReq::create(0, 0));
  const auto object_id = map.expect<SrvChangeMapReply>().get_objectIndex();

  step = "emote";
  map.send(CliSetAnimation::create(22, 0));  // a motion of the client's emote list
  const auto emote = map.expect<SrvSetAnimation>();
  check(emote.get_object_id() == object_id && emote.get_id() == 22, "the emote came back changed");

  std::printf("smoke: %s entered the map as object %u, emote returned\n", list.front().get_name().c_str(), object_id);
  return 0;
}
}  // namespace

int main(int argc, char* argv[]) {
  if (argc < 3) {
    std::fprintf(stderr, "usage: %s HOST TOKEN [CHARACTER_NAME] [LOGIN_PORT]\n", argv[0]);
    return 2;
  }
  const std::string name = argc > 3 ? argv[3] : "Smoke";
  const auto port = static_cast<uint16_t>(argc > 4 ? std::atoi(argv[4]) : 29000);

  // A server that never answers fails the test instead of hanging it.
  std::thread([] {
    std::this_thread::sleep_for(std::chrono::seconds(60));
    std::fprintf(stderr, "smoke: no answer within 60 s (step: %s)\n", step.load());
    std::_Exit(1);
  }).detach();

  try {
    return run(argv[1], port, argv[2], name);
  } catch (const std::exception& e) {
    std::fprintf(stderr, "smoke: failed at %s: %s\n", step.load(), e.what());
    return 1;
  }
}
