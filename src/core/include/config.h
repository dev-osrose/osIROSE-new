// Copyright 2016 Chirstopher Torres (Raven), L3nn0x
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
// http ://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

/*!
 * \file config.h
 *
 * \author L3nn0x
 * \date march 2016
 *
 * The configuration file
 */
#ifndef _CONFIG_H_
#define _CONFIG_H_

#include <spdlog/spdlog.h>
#include <string>
#include "logconsole.h"

#include <visit_struct/visit_struct.hpp>
#include <configuru.hpp>

namespace Core {

/*!
 * \class Config
 *
 * \brief The configuration class
 *
 * This class is used to fetch the configuration from a config file, or create it if it doesn't exist
 * The file is in \s Json format to make it easier to read and modify
 *
 * \note This class is a singleton because the configuration is the same across the entire server
 */
class Config {
 public:
  /*!
   * \brief Function to get the single instance of the Config class
   *
   * This function will create a \s Config instance with specified filename on first call. It'll afterwards just return the instance
   *
   * \param[in] filename The name of the configuration file to be loaded/created. It'll only be used on the fisrt call and thus can be ignored afterwards.
   * \param[out] Config& The \s Config instance
   */
  static Config &getInstance(std::string filename = "server.json");

 private:
  Config(std::string filename);
  Config(const Config &) = delete;
  Config &operator=(const Config &) = delete;
  ~Config();

  std::string file_;

 public:
  struct Database {
    std::string host = "127.0.0.1";
    std::string database = "osirose";
    std::string user = "root";
    std::string password = "";
    uint16_t port = 3306;
  };
  struct ServerData {
    uint32_t id = 0;
    std::string externalIp = "127.0.0.1";
    std::string listenIp = "127.0.0.1";
    std::string iscListenIp = "127.0.0.1";
    std::string autoConfigureUrl = "http://ipv4.myexternalip.com/raw";
#ifndef _WIN32
    std::string core_dump_path = "/tmp";
#else
    std::string core_dump_path = ".";
#endif
    std::string crash_report_url = "";
    uint32_t parentId = 0;
    uint32_t maxConnections = 0;
    uint32_t maxThreads = 512;
    bool useThreads = true;
    bool autoConfigureAddress = false;
    uint8_t accessLevel = 1;
    uint8_t mode = 0;
  };
  struct LoginServer {
    bool createAccountOnFail = false;
    uint16_t clientPort = 29000;
    uint16_t iscPort = 29010;
    uint16_t healthPort = 30000;
    uint8_t accessLevel = 1;
    uint8_t logLevel = 2;
  };
  struct CharServer {
    std::string worldName = "osIROSE";
    std::string loginIp = "127.0.0.1";
    std::string loginUser = "login";
    std::string loginPassword = "9f86d081884c7d659a2feaa0c55ad015a3bf4f1b2b0b822cd15d6c15b0f00a08";
    uint16_t clientPort = 29100;
    uint16_t iscPort = 29110;
    uint16_t healthPort = 30100;
    bool instantCharDelete = true;
    uint8_t accessLevel = 1;
    std::string dataDir = "srv_data";  // rose_data_converter's JSON export (init_avatar.json)
    uint8_t logLevel = 2;
  };
  // A GM command's access level, changed from its built-in one.
  struct GmCommandLevel {
    std::string command;  // with its "/", e.g. "/item" or "/set other"
    uint16_t level = 0;
  };
  struct MapServer {
    std::string channelName = "Athena";
    std::string charIp = "127.0.0.1";
    std::string charUser = "char";
    std::string charPassword = "9f86d081884c7d659a2feaa0c55ad015a3bf4f1b2b0b822cd15d6c15b0f00a08";
    uint16_t clientPort = 29200;
    uint16_t iscPort = 29210;
    uint16_t healthPort = 30200;
    uint8_t accessLevel = 1;
    std::vector<uint16_t> mapId = {1, 2, 3, 5, 6, 8, 9, 11, 15, 16, 17, 20, 21, 22, 23, 24, 25, 26, 27, 28, 31, 32, 33, 37, 51, 52, 53, 54, 55, 56, 57, 59, 61, 62, 63};
    std::string luaScript = "scripts/root.lua";
    std::string dataDir = "srv_data";  // rose_data_converter's JSON export
    std::vector<GmCommandLevel> gmCommandLevels;  // overrides of the built-in levels
    uint8_t logLevel = 2;
  };
  struct NodeServer {
    std::string loginIp = "127.0.0.1";
    uint16_t loginPort = 29000;
    uint16_t healthPort = 30000; // Same default as login server since it is basically a proxy
    uint8_t logLevel = 2;
    // Limits on the clients; 0 turns one off. The TLS handshake's is
    // ssl.handshakeTimeoutSeconds.
    uint32_t maxConnections = 4096;          // open at once, in all
    uint32_t maxConnectionsPerAddress = 32;  // open at once from one address
    uint32_t packetsPerSecond = 100;         // a connection's frames past its burst; the rest are dropped
    uint32_t packetBurst = 200;
    uint32_t floodKickSeconds = 20;          // seconds over that rate, of the last floodWindowSeconds,
    uint32_t floodWindowSeconds = 30;        // that close the connection (at most 64)
    uint32_t loginTimeoutSeconds = 30;       // to log in or join after connecting
    uint32_t charSelectPerSecond = 1;        // character lists, creations and deletions, each past
    uint32_t charSelectBurst = 5;            // its burst: later ones wait their turn
    uint32_t sendTimeoutSeconds = 60;        // a write to a client that has stopped reading
    uint32_t maxPlayers = 0;                 // past it a login is told TOO_MANY_USERS
    uint32_t playerGraceSeconds = 30;        // a player's place, after its last connection closes
  };
  /// TLS material, shared by every server and ISC client in this deployment.
  /// Only consulted in a build with ENABLE_SSL=ON; in that build a listening
  /// server refuses to start without a usable certificate and key.
  struct Ssl {
    // Server side (listening sockets).
    std::string certificateChainFile = "";
    std::string privateKeyFile = "";
    std::string privateKeyPassword = "";
    std::string dhParamsFile = "";
    std::string clientCaFile = "";
    bool requireClientCert = false;
    uint32_t handshakeTimeoutSeconds = 10;

    // Client side (outbound ISC connections).
    // verifyPeer defaults to true: a private deployment using its own CA must
    // point caFile at that CA. Turning verification off leaves the connection
    // encrypted but unauthenticated.
    bool verifyPeer = true;
    std::string caFile = "";
    std::string caPath = "";
    std::string sniHostname = "";

    std::string cipherList = "";
  };
  struct Configuration {
    Database database;
    ServerData serverData;
    LoginServer loginServer;
    CharServer charServer;
    MapServer mapServer;
    NodeServer nodeServer;
    Ssl ssl;
  };

 private:
  Configuration config_;

 public:
  Database& database() { return config_.database; }
  ServerData& serverData() { return config_.serverData; }
  LoginServer& loginServer() { return config_.loginServer; }
  CharServer& charServer() { return config_.charServer; }
  MapServer& mapServer() { return config_.mapServer; }
  NodeServer& nodeServer() { return config_.nodeServer; }
  Ssl& ssl() { return config_.ssl; }

};

}

VISITABLE_STRUCT(Core::Config::Database, host, database, user, password, port);
VISITABLE_STRUCT(Core::Config::ServerData, id, externalIp, listenIp, iscListenIp, autoConfigureUrl, core_dump_path, crash_report_url, parentId, maxConnections, useThreads, autoConfigureAddress, maxThreads, accessLevel, mode);
VISITABLE_STRUCT(Core::Config::LoginServer, createAccountOnFail, clientPort, iscPort, healthPort, accessLevel, logLevel);
VISITABLE_STRUCT(Core::Config::CharServer, worldName, loginIp, loginUser, loginPassword, clientPort, iscPort, healthPort, instantCharDelete, accessLevel, dataDir, logLevel);
VISITABLE_STRUCT(Core::Config::GmCommandLevel, command, level);
VISITABLE_STRUCT(Core::Config::MapServer, channelName, charIp, charUser, charPassword, clientPort, iscPort, healthPort, accessLevel, mapId, luaScript, dataDir, gmCommandLevels, logLevel);
VISITABLE_STRUCT(Core::Config::NodeServer, loginIp, loginPort, healthPort, logLevel, maxConnections,
                 maxConnectionsPerAddress, packetsPerSecond, packetBurst, floodKickSeconds, floodWindowSeconds,
                 loginTimeoutSeconds, charSelectPerSecond, charSelectBurst, sendTimeoutSeconds, maxPlayers,
                 playerGraceSeconds);
VISITABLE_STRUCT(Core::Config::Ssl, certificateChainFile, privateKeyFile, privateKeyPassword, dhParamsFile, clientCaFile, requireClientCert, handshakeTimeoutSeconds, verifyPeer, caFile, caPath, sniHostname, cipherList);
VISITABLE_STRUCT(Core::Config::Configuration, database, serverData, loginServer, charServer, mapServer, nodeServer, ssl);

#endif /* !_CONFIG_H_ */
