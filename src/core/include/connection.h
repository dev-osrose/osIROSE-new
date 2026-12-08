#pragma once

#include "connectionpool.h"
#include "osiroseDatabase.h"
#include <sqlpp23/sqlpp23.h>
#if defined(ENABLE_MYSQL) || defined(ENABLE_MARIADB)
#  include <sqlpp23/mysql/mysql.h>
#  include "mysqlconnection.h"
#endif


namespace Core {


#if defined(ENABLE_MYSQL) || defined(ENABLE_MARIADB)
struct Osirose {
    using type = sqlpp::mysql::connection;
};

extern ConnectionPool<Osirose> &connectionPool;
#endif

using AccountTable = osiroseDatabase::Accounts;
using SessionTable = osiroseDatabase::Sessions;
using LoginTokenTable = osiroseDatabase::LoginTokens;
using CharacterTable = osiroseDatabase::Characters;
using InventoryTable = osiroseDatabase::Inventory;
using BankTable = osiroseDatabase::Bank;
using StorageTable = osiroseDatabase::Storage;
using SkillTable = osiroseDatabase::Skill;
using HotbarTable = osiroseDatabase::Hotbar;
using QuestDataTable = osiroseDatabase::QuestData;
using NpcVariableTable = osiroseDatabase::NpcVariable;
using FriendsTable = osiroseDatabase::Friends;
using MemoTable = osiroseDatabase::Memos;
using ClanTable = osiroseDatabase::ListClan;
using ClanSkillTable = osiroseDatabase::ClanSkills;
using PartyTable = osiroseDatabase::Party;
using PartyMembersTable = osiroseDatabase::PartyMembers;


}
