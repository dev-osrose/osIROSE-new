cmake_minimum_required(VERSION 3.11 FATAL_ERROR)

include(GoogleTest)

# Configure some handy variables.
set(PROJECT_LIB osirose-lib)

# Grab all other files that can be used in the tests.
file(GLOB_RECURSE LOGIN_HEADERS . ${CMAKE_SOURCE_DIR}/src/login/*.h)
file(GLOB_RECURSE CHAR_HEADERS . ${CMAKE_SOURCE_DIR}/src/char/*.h)
file(GLOB_RECURSE MAP_HEADERS . ${CMAKE_SOURCE_DIR}/src/map/*.h)

file(GLOB_RECURSE LOGIN_SOURCE . ${CMAKE_SOURCE_DIR}/src/login/*.cpp)
file(GLOB_RECURSE CHAR_SOURCE . ${CMAKE_SOURCE_DIR}/src/char/*.cpp)
file(GLOB_RECURSE MAP_SOURCE . ${CMAKE_SOURCE_DIR}/src/map/*.cpp)

# Each server's main() would give the test binaries a second entry point.
list(REMOVE_ITEM LOGIN_SOURCE ${CMAKE_SOURCE_DIR}/src/login/src/main.cpp)
list(REMOVE_ITEM CHAR_SOURCE ${CMAKE_SOURCE_DIR}/src/char/src/main.cpp)
list(REMOVE_ITEM MAP_SOURCE ${CMAKE_SOURCE_DIR}/src/map/src/main.cpp)

set(SERVER_SOURCE
  ${LOGIN_SOURCE}
  ${CHAR_SOURCE}
  ${MAP_SOURCE}
)

set(HEADERS
  ${LOGIN_HEADERS}
  ${CHAR_HEADERS}
  ${MAP_HEADERS}
)

#build the lib
project(${PROJECT_LIB})

add_library(${PROJECT_LIB} STATIC ${SERVER_SOURCE} ${HEADERS})
target_include_directories(${PROJECT_LIB} PUBLIC $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/src/login/include>)
target_include_directories(${PROJECT_LIB} PUBLIC $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/src/char/include>)
target_include_directories(${PROJECT_LIB} PUBLIC $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/src/map/include>)

add_dependencies(${PROJECT_LIB} RoseCommon)
target_link_libraries(${PROJECT_LIB} PUBLIC RoseCommon)

# The map sources need Lua and curl; without these the first test that pulls in
# entity_system.o or any lua_*.cpp fails to link.
if(NOT LUA_FOUND)
  add_dependencies(${PROJECT_LIB} lua::lua)
endif()
target_link_libraries(${PROJECT_LIB} PUBLIC lua::lua CURL::libcurl ZLIB::ZLIB)
# And OpenSSL for the bank passwords' Argon2id, as the map server.
find_package(OpenSSL 3.2 REQUIRED COMPONENTS Crypto)
target_link_libraries(${PROJECT_LIB} PUBLIC OpenSSL::Crypto)

SET_PROPERTY(TARGET ${PROJECT_LIB}                PROPERTY FOLDER "Tests")

#-----------------------------------------------------------------------------
# Unit test helper macros
#
# compile_test      - links the whole server lib. Use when the unit under test
#                     lives in a translation unit that reaches EntitySystem.
# compile_unit_test - compiles the named sources straight into the test binary
#                     and links only Core. Keeps pure tests hermetic and fast.
#-----------------------------------------------------------------------------
macro (_test_common TEST_NAME)
  target_include_directories(${TEST_NAME}
    PRIVATE
      $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
  )

  target_link_libraries(${TEST_NAME}
    PRIVATE
      ${COVERAGE_LIBRARIES}
      GTest::gtest
      GTest::gtest_main
  )

  if (MSVC)
    set_target_properties(${TEST_NAME} PROPERTIES COMPILE_FLAGS "/wd4503")
    target_link_libraries(${TEST_NAME} PRIVATE wsock32.lib)
  endif()

  # Listing the tests runs each new binary once at build time; on Windows the
  # virus scan of a new .exe alone can pass the default 5 s.
  gtest_discover_tests(${TEST_NAME} DISCOVERY_TIMEOUT 60)

  # Their own folder, so bin/ holds only what ships.
  set_target_properties(${TEST_NAME} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests/bin)
  SET_PROPERTY(TARGET ${TEST_NAME}                PROPERTY FOLDER "Tests")
endmacro (_test_common)

macro (compile_test name path)
  set(TEST_NAME Test${name})

  add_executable(${TEST_NAME} ${path})

  add_dependencies(${TEST_NAME} ${PROJECT_LIB})
  target_link_libraries(${TEST_NAME} PRIVATE ${PROJECT_LIB} RoseCommon)

  _test_common(${TEST_NAME})
endmacro (compile_test)

macro (compile_unit_test name)
  set(TEST_NAME Test${name})

  add_executable(${TEST_NAME} ${ARGN})

  add_dependencies(${TEST_NAME} Core)
  target_link_libraries(${TEST_NAME} PRIVATE Core)

  _test_common(${TEST_NAME})
endmacro (compile_unit_test)

#---------------------------------
#build the actual tests
if(WITH_COVERAGE_REPORTS)
  include(CodeCoverage)

  set(COVERAGE_IGNORE_LIST
    "/usr/*"
    "${CMAKE_SOURCE_DIR}/tools/*"
    "${CMAKE_SOURCE_DIR}/3rdparty/*"
    "${CMAKE_SOURCE_DIR}/src/tests/*"
    "${CMAKE_SOURCE_DIR}/src/rosecommon/*/packets/*"
  )
  SETUP_TARGET_FOR_COVERAGE(
    NAME coverage
    EXECUTABLE ctest coverage "--output-on-failure"
    EXCLUDES ${COVERAGE_IGNORE_LIST}
  )
endif() # WITH_COVERAGE_REPORTS

# Hermetic: unit under test compiled directly, no server lib, no database.
compile_unit_test(IdManager src/test_id_manager.cpp ${CMAKE_SOURCE_DIR}/src/map/src/id_manager.cpp)
compile_unit_test(PasswordCheck src/test_password_check.cpp)
compile_unit_test(AccountAuth src/test_account_auth.cpp)
compile_unit_test(SessionRefresh src/test_session_refresh.cpp)
compile_unit_test(SchemaVersion src/test_schema_version.cpp)
compile_unit_test(ReconnectPacing src/test_reconnect_pacing.cpp)
compile_unit_test(NodeProxy src/test_node_proxy.cpp)
target_link_libraries(TestNodeProxy PRIVATE node-lib)
compile_unit_test(NodeIdleTimeout src/test_node_idle_timeout.cpp)
target_link_libraries(TestNodeIdleTimeout PRIVATE node-lib)
compile_unit_test(NodeChangeChar src/test_node_change_char.cpp)
target_link_libraries(TestNodeChangeChar PRIVATE node-lib)
compile_unit_test(NodeLimits src/test_node_limits.cpp)
target_link_libraries(TestNodeLimits PRIVATE node-lib)
compile_unit_test(NodeGate src/test_node_gate.cpp)
target_link_libraries(TestNodeGate PRIVATE node-lib)
target_include_directories(TestReconnectPacing PRIVATE ${CMAKE_SOURCE_DIR}/src/rosecommon/include)
target_compile_definitions(TestSchemaVersion PRIVATE SCHEMA_DIR="${CMAKE_SOURCE_DIR}/schema")
compile_unit_test(ItemSlots src/test_item_slots.cpp)
compile_unit_test(InventoryLayout src/test_inventory_layout.cpp)
compile_unit_test(SessionWorld src/test_session_world.cpp)
compile_unit_test(Config src/test_config.cpp)
compile_unit_test(CrashReport src/test_crash_report.cpp)
compile_unit_test(SslConfig src/test_ssl_config.cpp)

# Core defines ENABLE_CRASH_REPORTS PRIVATE (crash_report.h is pimpl'd, so no
# consumer needs crashpad's headers). The test does need to know which of the
# two implementations it is linked against, so it can skip instead of passing
# vacuously - hence repeating the definition here rather than making it PUBLIC.
if (WITH_CRASH_REPORTS)
  target_compile_definitions(TestCrashReport PRIVATE ENABLE_CRASH_REPORTS)
endif ()

target_include_directories(TestIdManager PRIVATE ${CMAKE_SOURCE_DIR}/src/map/include)
target_include_directories(TestInventoryLayout PRIVATE ${CMAKE_SOURCE_DIR}/src/map/include)
target_include_directories(TestSessionWorld PRIVATE ${CMAKE_SOURCE_DIR}/src/map/include)
target_include_directories(TestItemSlots PRIVATE ${CMAKE_SOURCE_DIR}/src/map/include)

compile_unit_test(GameData src/test_game_data.cpp ${CMAKE_SOURCE_DIR}/src/map/src/game_data.cpp ${CMAKE_SOURCE_DIR}/src/map/src/ai_data.cpp ${CMAKE_SOURCE_DIR}/src/map/src/walk_data.cpp ${CMAKE_SOURCE_DIR}/src/map/src/skills/skill_row.cpp
  ${CMAKE_SOURCE_DIR}/src/map/src/quests/quest_db.cpp ${CMAKE_SOURCE_DIR}/src/map/src/quests/conditions.cpp ${CMAKE_SOURCE_DIR}/src/map/src/quests/rewards.cpp)
target_include_directories(TestGameData PRIVATE ${CMAKE_SOURCE_DIR}/src/map/include ${CMAKE_SOURCE_DIR}/src/rosecommon/include)
target_compile_definitions(TestGameData PRIVATE TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")

# Need a MariaDB with the osirose schema (OSIROSE_TEST_DB_HOST); skip without one.
compile_unit_test(SqlInjectionDb src/test_sql_injection_db.cpp)
compile_unit_test(AccountAuthDb src/test_account_auth_db.cpp)
compile_unit_test(SchemaVersionDb src/test_schema_version_db.cpp)
compile_test(BankDb src/test_bank_db.cpp)
compile_test(WishlistDb src/test_wishlist_db.cpp)
compile_test(HotbarDb src/test_hotbar_db.cpp)
compile_test(SkillsDb src/test_skills_db.cpp)
compile_test(QuestLogDb src/test_quest_log_db.cpp)
compile_test(NpcVarsDb src/test_npc_vars_db.cpp)
compile_unit_test(CharacterDb src/test_character_db.cpp ${CMAKE_SOURCE_DIR}/src/char/src/character_db.cpp)
target_include_directories(TestCharacterDb PRIVATE ${CMAKE_SOURCE_DIR}/src/char/include)
compile_unit_test(CharacterPurgeDb src/test_character_purge_db.cpp ${CMAKE_SOURCE_DIR}/src/char/src/character_db.cpp)
target_include_directories(TestCharacterPurgeDb PRIVATE ${CMAKE_SOURCE_DIR}/src/char/include)
compile_unit_test(FriendsDb src/test_friends_db.cpp ${CMAKE_SOURCE_DIR}/src/char/src/friends_db.cpp ${CMAKE_SOURCE_DIR}/src/char/src/character_db.cpp)
target_include_directories(TestFriendsDb PRIVATE ${CMAKE_SOURCE_DIR}/src/char/include)
target_link_libraries(TestFriendsDb PRIVATE RoseCommon)
compile_unit_test(MemoDb src/test_memo_db.cpp ${CMAKE_SOURCE_DIR}/src/char/src/memos.cpp ${CMAKE_SOURCE_DIR}/src/char/src/character_db.cpp)
target_include_directories(TestMemoDb PRIVATE ${CMAKE_SOURCE_DIR}/src/char/include)
target_link_libraries(TestMemoDb PRIVATE RoseCommon)
compile_unit_test(ClansDb src/test_clans_db.cpp ${CMAKE_SOURCE_DIR}/src/char/src/clans_db.cpp ${CMAKE_SOURCE_DIR}/src/char/src/clans.cpp ${CMAKE_SOURCE_DIR}/src/char/src/clan_commands.cpp ${CMAKE_SOURCE_DIR}/src/char/src/clan_marks.cpp ${CMAKE_SOURCE_DIR}/src/char/src/clan_standing.cpp ${CMAKE_SOURCE_DIR}/src/char/src/clan_mark.cpp ${CMAKE_SOURCE_DIR}/src/char/src/clan_packets.cpp ${CMAKE_SOURCE_DIR}/src/char/src/character_db.cpp)
target_include_directories(TestClansDb PRIVATE ${CMAKE_SOURCE_DIR}/src/char/include)
target_link_libraries(TestClansDb PRIVATE RoseCommon ZLIB::ZLIB)
compile_unit_test(Memos src/test_memos.cpp ${CMAKE_SOURCE_DIR}/src/char/src/memos.cpp)
target_include_directories(TestMemos PRIVATE ${CMAKE_SOURCE_DIR}/src/char/include)
target_link_libraries(TestMemos PRIVATE RoseCommon)

# rose_ssl_config.h is header-only, so the test needs the include path but not
# the RoseCommon library. USE_SSL arrives on its own: Core links osirose_common
# PUBLIC and osIROSE-common-core defines it PUBLIC when ENABLE_SSL is on.
target_include_directories(TestSslConfig PRIVATE ${CMAKE_SOURCE_DIR}/src/rosecommon/include)

# These reach translation units that transitively require the server lib.
compile_test(ExpCurve src/test_exp_curve.cpp)
compile_test(LuaData src/test_lua_data.cpp)
# Systems and handlers through the test kit (kit/test_kit.h).
compile_test(EcsKit src/test_ecs_kit.cpp)
compile_test(IscPackets src/test_isc_packets.cpp)
compile_test(HandlerFuzz src/test_handler_fuzz.cpp)
compile_test(Movement src/test_movement.cpp)
compile_test(IdsInView src/test_ids_in_view.cpp)
compile_test(AttackChase src/test_attack_chase.cpp)
compile_test(RecvFactory src/test_recv_factory.cpp)
compile_test(NearbyMoves src/test_nearby_moves.cpp)
compile_test(ViewOnJoin src/test_view_on_join.cpp)
compile_test(ViewOnMapSwitch src/test_view_on_map_switch.cpp)
compile_test(SwitchSendsFirst src/test_switch_sends_first.cpp)
compile_test(Arrival src/test_arrival.cpp)
compile_test(PlayerRequests src/test_player_requests.cpp)
compile_test(BattleStats src/test_battle_stats.cpp)
compile_test(Damage src/test_damage.cpp)
compile_test(PvpDamage src/test_pvp_damage.cpp)
compile_test(MonsterCriticals src/test_monster_criticals.cpp)
compile_test(MapAlive src/test_map_alive.cpp)
compile_test(MapAliveDb src/test_map_alive_db.cpp)
compile_test(CharIdleTimeout src/test_char_idle_timeout.cpp)
target_link_libraries(TestCharIdleTimeout PRIVATE ZLIB::ZLIB)
compile_test(CharSessionDb src/test_char_session_db.cpp)
target_link_libraries(TestCharSessionDb PRIVATE ZLIB::ZLIB)
compile_test(CharIscAccept src/test_char_isc_accept.cpp)
target_link_libraries(TestCharIscAccept PRIVATE ZLIB::ZLIB)
compile_test(Swing src/test_swing.cpp)
compile_test(RunSpeed src/test_run_speed.cpp)
compile_test(Weight src/test_weight.cpp)
compile_test(Experience src/test_experience.cpp)
compile_test(Death src/test_death.cpp)
compile_test(Revive src/test_revive.cpp)
compile_test(LoginPlace src/test_login_place.cpp)
compile_test(GmAccess src/test_gm_access.cpp)
compile_test(GmHelp src/test_gm_help.cpp)
compile_test(GmLife src/test_gm_life.cpp)
compile_test(GmWorld src/test_gm_world.cpp)
compile_test(GmProgress src/test_gm_progress.cpp)
compile_test(GmSkill src/test_gm_skill.cpp)
compile_test(GmAcross src/test_gm_across.cpp)
compile_unit_test(AiData src/test_ai_data.cpp ${CMAKE_SOURCE_DIR}/src/map/src/ai_data.cpp)
target_include_directories(TestAiData PRIVATE ${CMAKE_SOURCE_DIR}/src/map/include)
compile_test(Ai src/test_ai.cpp)
compile_test(AiConditions src/test_ai_conditions.cpp)
compile_unit_test(LocalTime src/test_local_time.cpp)
compile_test(AiMoves src/test_ai_moves.cpp)
compile_test(AiChase src/test_ai_chase.cpp)
compile_test(AiAttacks src/test_ai_attacks.cpp)
compile_test(AiFights src/test_ai_fights.cpp)
compile_test(Teams src/test_teams.cpp)
compile_test(AiTeams src/test_ai_teams.cpp)
compile_test(Pk src/test_pk.cpp)
compile_test(PkFights src/test_pk_fights.cpp)
compile_test(Wearing src/test_wearing.cpp)
compile_test(Equip src/test_equip.cpp)
compile_test(Potions src/test_potions.cpp)
compile_test(UseItem src/test_use_item.cpp)
compile_test(Drops src/test_drops.cpp)
compile_test(Loot src/test_loot.cpp)
compile_test(Economy src/test_economy.cpp)
compile_test(Store src/test_store.cpp)
compile_test(Bank src/test_bank.cpp)
compile_test(BankPassword src/test_bank_password.cpp)
compile_test(Repair src/test_repair.cpp)
compile_test(CraftFormulas src/test_craft_formulas.cpp)
compile_test(Craft src/test_craft.cpp)
compile_test(MakeFormulas src/test_make_formulas.cpp)
compile_test(Make src/test_make.cpp)
compile_test(Riding src/test_riding.cpp)
compile_test(Ride src/test_ride.cpp)
compile_test(TwoSeats src/test_two_seats.cpp)
compile_test(Ammo src/test_ammo.cpp)
compile_test(Hotbar src/test_hotbar.cpp)
compile_test(SkillRow src/test_skill_row.cpp)
compile_test(Skillset src/test_skillset.cpp)
compile_test(Learning src/test_learning.cpp)
compile_test(Passives src/test_passives.cpp)
compile_test(Effects src/test_effects.cpp)
compile_test(States src/test_states.cpp)
compile_test(SkillEffect src/test_skill_effect.cpp)
compile_test(CastSelf src/test_cast_self.cpp)
compile_test(Casting src/test_casting.cpp)
compile_test(SkillDamage src/test_skill_damage.cpp)
compile_test(PvpSkillDamage src/test_pvp_skill_damage.cpp)
compile_test(SkillFilter src/test_skill_filter.cpp)
compile_test(CastTarget src/test_cast_target.cpp)
compile_test(Control src/test_control.cpp)
compile_test(ShownStates src/test_shown_states.cpp)
compile_test(SpawnTargets src/test_spawn_targets.cpp)
compile_test(AreaSkills src/test_area_skills.cpp)
compile_test(ScopedSkills src/test_scoped_skills.cpp)
compile_test(DamageShield src/test_damage_shield.cpp)
compile_test(SkillCooldowns src/test_skill_cooldowns.cpp)
compile_test(Scrolls src/test_scrolls.cpp)
compile_test(MonsterSkills src/test_monster_skills.cpp)
compile_test(MonsterTargetSkills src/test_monster_target_skills.cpp)
compile_test(Resurrection src/test_resurrection.cpp)
compile_test(Owners src/test_owners.cpp)
compile_test(Summons src/test_summons.cpp)
compile_test(SummonLife src/test_summon_life.cpp)
compile_test(CallIns src/test_call_ins.cpp)
compile_test(QuestLog src/test_quest_log.cpp)
compile_test(QuestDb src/test_quest_db.cpp)
compile_test(QuestConditions src/test_quest_conditions.cpp)
compile_test(QuestRewards src/test_quest_rewards.cpp)
compile_test(QuestRequests src/test_quest_requests.cpp)
compile_test(QuestResets src/test_quest_resets.cpp)
compile_test(WorldClock src/test_world_clock.cpp)
compile_test(QuestWorld src/test_quest_world.cpp)
compile_test(QuestObjects src/test_quest_objects.cpp)
compile_test(QuestTimers src/test_quest_timers.cpp)
compile_unit_test(WalkData src/test_walk_data.cpp ${CMAKE_SOURCE_DIR}/src/map/src/walk_data.cpp)
target_include_directories(TestWalkData PRIVATE ${CMAKE_SOURCE_DIR}/src/map/include)
compile_unit_test(StartingStats src/test_starting_stats.cpp ${CMAKE_SOURCE_DIR}/src/char/src/starting_stats.cpp)
target_include_directories(TestStartingStats PRIVATE ${CMAKE_SOURCE_DIR}/src/char/include)
target_compile_definitions(TestStartingStats PRIVATE TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
compile_unit_test(BeginnerSpots src/test_beginner_spots.cpp ${CMAKE_SOURCE_DIR}/src/char/src/beginner_spots.cpp)
target_include_directories(TestBeginnerSpots PRIVATE ${CMAKE_SOURCE_DIR}/src/char/include)
compile_unit_test(CharacterRules src/test_character_rules.cpp ${CMAKE_SOURCE_DIR}/src/char/src/character_rules.cpp)
target_include_directories(TestCharacterRules PRIVATE ${CMAKE_SOURCE_DIR}/src/char/include)
compile_test(PartyMap src/test_party_map.cpp)
compile_test(ClanMap src/test_clan_map.cpp)
compile_test(ClanQuests src/test_clan_quests.cpp)
compile_test(Trade src/test_trade.cpp)
compile_test(ReviveElsewhere src/test_revive_elsewhere.cpp)
compile_test(Shops src/test_shops.cpp)
compile_test(ShopDeals src/test_shop_deals.cpp)
compile_test(PacketDefaults src/test_packet_defaults.cpp)
compile_test(PartyExp src/test_party_exp.cpp)
compile_test(PartyLoot src/test_party_loot.cpp)
compile_test(QuestParty src/test_quest_party.cpp)
compile_test(SocialChat src/test_social_chat.cpp)
compile_unit_test(Parties src/test_parties.cpp src/test_party_kill.cpp ${CMAKE_SOURCE_DIR}/src/char/src/parties.cpp ${CMAKE_SOURCE_DIR}/src/char/src/parties_members.cpp ${CMAKE_SOURCE_DIR}/src/char/src/parties_exp.cpp)
compile_unit_test(Messenger src/test_messenger.cpp ${CMAKE_SOURCE_DIR}/src/char/src/messenger.cpp)
target_include_directories(TestMessenger PRIVATE ${CMAKE_SOURCE_DIR}/src/char/include)
target_link_libraries(TestMessenger PRIVATE RoseCommon)
compile_unit_test(MessengerPackets src/test_messenger_packets.cpp)
target_link_libraries(TestMessengerPackets PRIVATE RoseCommon)
compile_unit_test(Clans src/test_clans.cpp ${CMAKE_SOURCE_DIR}/src/char/src/clans.cpp ${CMAKE_SOURCE_DIR}/src/char/src/clan_commands.cpp ${CMAKE_SOURCE_DIR}/src/char/src/clan_marks.cpp ${CMAKE_SOURCE_DIR}/src/char/src/clan_standing.cpp ${CMAKE_SOURCE_DIR}/src/char/src/clan_mark.cpp ${CMAKE_SOURCE_DIR}/src/char/src/clan_packets.cpp)
target_include_directories(TestClans PRIVATE ${CMAKE_SOURCE_DIR}/src/char/include)
target_link_libraries(TestClans PRIVATE RoseCommon ZLIB::ZLIB)
compile_unit_test(ClanMark src/test_clan_mark.cpp ${CMAKE_SOURCE_DIR}/src/char/src/clan_mark.cpp)
target_include_directories(TestClanMark PRIVATE ${CMAKE_SOURCE_DIR}/src/char/include)
target_link_libraries(TestClanMark PRIVATE ZLIB::ZLIB)
compile_unit_test(ClanMarks src/test_clan_marks.cpp ${CMAKE_SOURCE_DIR}/src/char/src/clans.cpp ${CMAKE_SOURCE_DIR}/src/char/src/clan_commands.cpp ${CMAKE_SOURCE_DIR}/src/char/src/clan_marks.cpp ${CMAKE_SOURCE_DIR}/src/char/src/clan_standing.cpp ${CMAKE_SOURCE_DIR}/src/char/src/clan_mark.cpp ${CMAKE_SOURCE_DIR}/src/char/src/clan_packets.cpp)
target_include_directories(TestClanMarks PRIVATE ${CMAKE_SOURCE_DIR}/src/char/include)
target_link_libraries(TestClanMarks PRIVATE RoseCommon ZLIB::ZLIB)
compile_unit_test(ClanStanding src/test_clan_standing.cpp ${CMAKE_SOURCE_DIR}/src/char/src/clans.cpp ${CMAKE_SOURCE_DIR}/src/char/src/clan_commands.cpp ${CMAKE_SOURCE_DIR}/src/char/src/clan_marks.cpp ${CMAKE_SOURCE_DIR}/src/char/src/clan_standing.cpp ${CMAKE_SOURCE_DIR}/src/char/src/clan_mark.cpp ${CMAKE_SOURCE_DIR}/src/char/src/clan_packets.cpp)
target_include_directories(TestClanStanding PRIVATE ${CMAKE_SOURCE_DIR}/src/char/include)
target_link_libraries(TestClanStanding PRIVATE RoseCommon ZLIB::ZLIB)
compile_unit_test(Chatrooms src/test_chatrooms.cpp ${CMAKE_SOURCE_DIR}/src/char/src/chatrooms.cpp)
target_include_directories(TestChatrooms PRIVATE ${CMAKE_SOURCE_DIR}/src/char/include)
target_link_libraries(TestChatrooms PRIVATE RoseCommon)
target_include_directories(TestParties PRIVATE ${CMAKE_SOURCE_DIR}/src/char/include)
target_link_libraries(TestParties PRIVATE RoseCommon)
compile_test(ClientIndexes src/test_client_indexes.cpp)
target_include_directories(TestClientIndexes PRIVATE ${CMAKE_SOURCE_DIR}/src/char/include)
target_sources(TestClientIndexes PRIVATE ${CMAKE_SOURCE_DIR}/src/char/src/character_db.cpp)
