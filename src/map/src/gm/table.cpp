#include "gm/commands.h"

#include "call.h"

#include <array>

// Every command: its level, handler and help.
namespace Gm {
namespace {
constexpr uint16_t support = 100, gm = 200, admin = 300;

// The groups /help lists them in.
constexpr std::string_view in_info = "Info", in_travel = "Travel", in_player = "Player",
                           in_items = "Items and money", in_monsters = "Monsters and maps",
                           in_chat = "Chat and moderation";

const std::array<Command, 26> table{{
    {"/help", support, help, in_info, "lists your commands, or explains one", "/help [command]",
     "[command]: a command's name, with or without its /; without it, the list of your commands",
     "/help\n/help set"},
    {"/pos", support, position, in_info, "where you are: your map, and x and y in units and in metres", "/pos",
     "No arguments", "/pos"},
    {"/tp", gm, teleport, in_travel, "moves you, or a player on this map, to a place on any map",
     "/tp <map> <x> <y> [object id]",
     "<map>: the map number, 1 or more (/pos shows yours)\n"
     "<x> <y>: where on that map, in metres (/pos shows them); decimals allowed\n"
     "[object id]: a player on this map by object id, not one above your level; without it, you",
     "/tp 1 5240 5200\n/tp 2 5100 5300 12"},
    {"/goto", gm, go_to, in_travel, "takes you to a player, on any map", "/goto <name>",
     "<name>: an online character, on any map", "/goto Alice"},
    {"/summon", gm, summon, in_travel, "brings a living player on any map to you", "/summon <name>",
     "<name>: a living online character on any map, not one above your level", "/summon Alice"},
    {"/heal", gm, heal, in_player, "health and mana to full, yours or a living player's on this map", "/heal [name]",
     "[name]: a living player on this map, not one above your level; without it, you", "/heal\n/heal Alice"},
    {"/die", gm, die, in_player, "you die where you stand, by no one, losing nothing", "/die", "No arguments", "/die"},
    {"/invincible", gm, invincible, in_player, "nothing hurts you until you say off or leave this map",
     "/invincible [on|off]", "[on|off]: on or off; without it, switches", "/invincible\n/invincible off"},
    {"/set", gm, set, in_player, "sets one ability, yours or a player's", "/set <ability> <value> [name]",
     "<ability>: str dex int con cha sen (stats, 0-65535), job (class number), statpoints skillpoints (0-32767), "
     "hp mp (1 to the maximum), stamina, union (0-10)\n"
     "<value>: a whole number; one out of the ability's range is held to it\n"
     "[name]: a player on this map, not one above your level; without it, you\n"
     "Levels and experience: /level and /exp",
     "/set str 50\n/set statpoints 100 Alice"},
    {"/exp", gm, exp, in_player, "experience, as a kill gives it, with each level's points", "/exp <amount> [name]",
     "<amount>: experience points, 1-4294967295\n"
     "[name]: a living player on this map, not one above your level; without it, you",
     "/exp 5000\n/exp 100000 Alice"},
    {"/level", gm, level, in_player, "levels up, with each level's stat and skill points (levels only go up)",
     "/level <level> [name]",
     "<level>: 1-210, above the current level\n"
     "[name]: a living player on this map, not one above your level; without it, you",
     "/level 50\n/level 100 Alice"},
    {"/skill", gm, skill, in_player, "learns a skill (no needs, no points), forgets one, or resets skills",
     "/skill <id> [name] | forget <id> [name] | reset [name]",
     "<id>: a skill number; learning it says the slot it went to\n"
     "forget <id>: forgets that skill\n"
     "reset: forgets the skills past the first page and gives their points back\n"
     "[name]: a player on this map, not one above your level; without it, you",
     "/skill 201\n/skill forget 201\n/skill reset Alice"},
    {"/item", gm, item, in_items, "adds an item to your inventory",
     "/item <id> <type> [amount] [refine] [durability] [socket]",
     "<id>: the item's number within its type\n"
     "<type>: 1 face, 2 head, 3 body, 4 hands, 5 feet, 6 back, 7 jewelry, 8 weapon, 9 shield, 10 usable, 11 gem, "
     "12 material, 13 quest, 14 cart parts\n"
     "[amount]: how many, for items that stack (default 1)\n"
     "[refine]: 0-9 (default 0)\n"
     "[durability]: 40-120 (default 70)\n"
     "[socket]: 1 for a socket, 0 for none (default 0)",
     "/item 1 8\n/item 101 10 20"},
    {"/zuly", gm, zuly, in_items, "adds money; a negative amount takes it", "/zuly <amount>",
     "<amount>: a whole number of zuly; negative takes it, never more than you have", "/zuly 100000\n/zuly -500"},
    {"/mon", gm, monsters, in_monsters, "spawns monsters within 5 m, wild or owned by you or a player",
     "/mon <monster id> [count] [mine|<name>]",
     "<monster id>: the monster's number\n"
     "[count]: how many (default 1); at most 50, more makes 50\n"
     "[mine|<name>]: mine: yours, as a summon is; a player's name: theirs, around them; without it, wild\n"
     "They do not respawn",
     "/mon 1\n/mon 1 10\n/mon 1 3 mine"},
    {"/killall", gm, killall, in_monsters, "kills the monsters around you, by no one: no experience, no drops",
     "/killall <metres>", "<metres>: how far around you, more than 0 up to 1000; decimals allowed", "/killall 20"},
    {"/regen", admin, regen, in_monsters, "starts or stops your map's spawn points", "/regen on|off",
     "on|off: on starts them, off stops them (until the map server restarts)", "/regen off\n/regen on"},
    {"/broadcast", gm, broadcast, in_chat, "an announcement on every map", "/broadcast <message>",
     "<message>: the text, spaces and all\nNot while you are muted", "/broadcast Server restart in 10 minutes"},
    {"/whisper", gm, whisper, in_chat, "a whisper to a character on any map", "/whisper <name> <message>",
     "<name>: an online character, on any map\n<message>: the text, spaces and all\nNot while you are muted",
     "/whisper Alice Hello from the GM team"},
    {"/kick", gm, kick, in_chat, "takes a player on any map out of the game", "/kick <name>",
     "<name>: an online character on any map, not one above your level, not you", "/kick Alice"},
    {"/mute", gm, mute, in_chat, "no chat for a while, kept across logins", "/mute <name> <minutes> [reason]",
     "<name>: an online character on any map, not one above your level, not you\n"
     "<minutes>: 1-10080 (a week)\n"
     "[reason]: words for the GM log",
     "/mute Alice 60\n/mute Alice 1440 spam"},
    {"/unmute", gm, unmute, in_chat, "lifts a mute", "/unmute <name>",
     "<name>: an online character on any map, not one above your level, not you", "/unmute Alice"},
    // Not commands: the level a command needs to act on another player.
    {"/set other", admin},
    {"/exp other", admin},
    {"/level other", admin},
    {"/skill other", admin},
}};
}  // namespace

std::span<const Command> commands() { return table; }

}  // namespace Gm
