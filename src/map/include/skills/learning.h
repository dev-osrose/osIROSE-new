#pragma once

#include "entity.h"
#include "skills/skillset.h"

#include "cli_skill_level_req.h"
#include "srv_skill_learn.h"

class EntitySystem;

// Telling the player about its skills (Recv_cli_SKILL_LEVELUP_REQ, skill
// books, rewards and /skill): the Skillset rules with their packets.
namespace Skillset {
using LearnResult = RoseCommon::Packet::SrvSkillLearn::SkillLearnResult;

// PAKCS_SKILL_LEVEL_REQ: the skill in a slot up to its next row; answered
// with PAKWC_SKILL_LEVEL_REPLY (the slot's skill and the points now).
void level_request(EntitySystem&, Entity, const RoseCommon::Packet::CliSkillLevelReq&);
// A skill book: learns row `id`, telling the player either way; false (the
// book is kept) when it cannot be learned.
bool read_book(Registry&, Entity, uint16_t id);
// PAKWC_SKILL_LEARN: `id` learned in `slot`, deleted from it, or why not,
// with the skill points now.
void tell(Registry&, Entity, LearnResult, uint16_t slot, uint16_t id);
// A skill forgotten: the player is told, and the hotbar icons on its slot
// go.
void forgot(Registry&, Entity, const Forgotten&);
// The skills changed: what follows from them is worked out again.
void changed(Registry&, Entity);
}  // namespace Skillset
