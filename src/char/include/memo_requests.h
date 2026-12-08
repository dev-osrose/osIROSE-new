#pragma once

#include "cli_memo.h"

class CCharServer;
class User;

namespace Char {
// PAKCS_MEMO on the world server connection: how many memos, a page of
// them, or one left for someone.
void memo(const RoseCommon::Packet::CliMemo& packet, CCharServer& server, User& user);
// After login: how many memos wait, when there are any (the client then
// asks for them).
void tell_memo_count(CCharServer& server, const User& user);
}  // namespace Char
