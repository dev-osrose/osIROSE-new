#include "dataconsts.h"
#include "cmapclient.h"
#include "combat/player.h"
#include "riding/ride.h"
#include "riding/two_seats.h"
#include "combat/combat.h"
#include "entity_system.h"
#include "components/basic_info.h"
#include "components/stats.h"
#include "components/computed_values.h"
#include "cli_stat_add_req.h"
#include "cli_toggle_move.h"
#include "cli_set_animation.h"
#include "srv_stat_add_reply.h"
#include "srv_toggle_move.h"
#include <cmath>
#include "combat/speed.h"
#include "systems/emotes.h"


using namespace RoseCommon;
using namespace Player;

void Player::add_stat(EntitySystem& entitySystem, Entity entity, const RoseCommon::Packet::CliStatAddReq& packet) {
	auto& basicInfo = entitySystem.get_component<Component::BasicInfo>(entity);
	auto& stats = entitySystem.get_component<Component::Stats>(entity);
	using Stat = Packet::CliStatAddReq::Stat;
	const Stat stat = packet.get_stat();
	if (stat > Stat::SEN) return;
	uint32_t neededStatPoints = 0;
	uint16_t newStatValue = 0;
	// Calculating the needed points for a stat raise
	switch(stat)
    {
		case Stat::STR: neededStatPoints = (int)floor((float)stats.str / 5); break;
		case Stat::DEX: neededStatPoints = (int)floor((float)stats.dex / 5); break;
		case Stat::INT: neededStatPoints = (int)floor((float)stats.int_ / 5); break;
		case Stat::CON: neededStatPoints = (int)floor((float)stats.con / 5); break;
		case Stat::CHA: neededStatPoints = (int)floor((float)stats.charm / 5); break;
		case Stat::SEN: neededStatPoints = (int)floor((float)stats.sense / 5); break;
	}

	// Is there enough stat points AND stat is not maxed?
	if (basicInfo.statPoints >= neededStatPoints && neededStatPoints < (MAX_STAT / 5)) {
		switch(stat)
        {
			case Stat::STR: newStatValue = ++stats.str; break;
			case Stat::DEX: newStatValue = ++stats.dex; break;
			case Stat::INT: newStatValue = ++stats.int_; break;
			case Stat::CON: newStatValue = ++stats.con; break;
			case Stat::CHA: newStatValue = ++stats.charm; break;
			case Stat::SEN: newStatValue = ++stats.sense; break;
		}
		basicInfo.statPoints -= neededStatPoints;
		// Updating HP & MP
		Combat::updateStats(entitySystem, entity);
		auto pStat = Packet::SrvStatAddReply::create(static_cast<Packet::SrvStatAddReply::Stat>(stat), newStatValue);
		entitySystem.send_to(entity, pStat);
	}

}

void Player::toggle_player_move(EntitySystem& entitySystem, Entity entity, const RoseCommon::Packet::CliToggleMove& packet) {
    auto logger = Core::CLog::GetLogger(Core::log_type::GENERAL).lock();

	Packet::CliToggleMove::ToggleMove moveType = packet.get_type();
	auto& computedValues = entitySystem.get_component<Component::ComputedValues>(entity);
	logger->debug("movecmd is {} and current moveMode is {} and current cmd {} and currentspd is {}", static_cast<uint8_t>(moveType), static_cast<uint8_t>(computedValues.moveMode), static_cast<uint16_t>(computedValues.command), computedValues.runSpeed);
	// A rider or a guest neither sits nor runs: DRIVE gets it off or out.
	if (moveType == Packet::CliToggleMove::DRIVE) {
		Riding::toggle_ride(entitySystem, entity);
		return;
	}
	if (computedValues.moveMode == MoveMode::DRIVE || Riding::passenger(entitySystem.registry(), entity)) return;
	if (moveType == Packet::CliToggleMove::RUN) {
		if (computedValues.runSpeed > WALK_SPEED) {
			computedValues.moveMode = MoveMode::WALK;
			computedValues.runSpeed = WALK_SPEED;
		} else {
			computedValues.moveMode = MoveMode::RUN;
			computedValues.runSpeed = Battle::move_speed(entitySystem.registry(), entity); 
		}
	} else if (moveType == Packet::CliToggleMove::SIT) {
		if (computedValues.moveMode == MoveMode::SITTING) {
			computedValues.command = Command::STOP;
			computedValues.moveMode = computedValues.runSpeed == WALK_SPEED ? MoveMode::WALK : MoveMode::RUN;
		} else if (computedValues.moveMode == MoveMode::WALK || computedValues.moveMode == MoveMode::RUN) {
			computedValues.command = Command::SIT;
		}
		computedValues.moveMode = MoveMode::SITTING;
	}
	// The reply's states are the move modes' numbers.
	static_assert(Packet::SrvToggleMove::SIT == MoveMode::SITTING && Packet::SrvToggleMove::WALK == MoveMode::WALK
		&& Packet::SrvToggleMove::RUN == MoveMode::RUN && Packet::SrvToggleMove::DRIVE == MoveMode::DRIVE);
	auto pToggle = Packet::SrvToggleMove::create(static_cast<Packet::SrvToggleMove::ToggleMoveState>(computedValues.moveMode));
	logger->debug("runSpd is {} new moveMode is {}",computedValues.runSpeed, static_cast<uint8_t>(computedValues.moveMode));
	pToggle.set_run_speed(computedValues.runSpeed);
	auto& basicInfo = entitySystem.get_component<Component::BasicInfo>(entity);
	pToggle.set_object_id(basicInfo.id);
	entitySystem.send_map(pToggle);
}

void Player::set_animation(EntitySystem& entitySystem, Entity entity, const RoseCommon::Packet::CliSetAnimation& packet) {
	Systems::emote(entitySystem.registry(), entity, packet.get_id(), packet.get_value());
}
