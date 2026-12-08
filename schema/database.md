# Database

`migrations/01-osirose.sql` holds the current schema. Item data is not in the database: the map server reads it from the converter's `srv_data` export (see the README, Game Data).

## Updates

A database made from `migrations/01-osirose.sql` is current. An older one is brought up to date by
`migrate.sh` (Docker's `migrate` service runs it before the servers start), which applies each
`updates/NNNN-*.sql` above the database's `schema_version`. The servers refuse to start on a database
behind `Core::required_schema_version`.

To change the schema:

1. Add `updates/NNNN-what.sql` with the next number (plain SQL, no `DELIMITER`).
2. Make the same change in `migrations/01-osirose.sql` (the C++ table code is generated from it) and
   add NNNN to its `INSERT INTO schema_version`.
3. Set `required_schema_version` in `src/core/include/schema_version.h` to NNNN.

CI checks that `baseline.sql` (the schema of 2026-12, version 0) plus the updates equals
`migrations/01-osirose.sql`, and that `required_schema_version` is the highest update.

The osirose database is defined as such:

## Table accounts
This table holds the account information (username, password, salt, access, active, platinium...) You can create and/or delete accounts here. This table cascade delete every linked character.
The salt is used as part of the password storing. This is to avoid a rainbow attack on the stored passwords in case the table is stolen.
There are a couple of stored procedures that can be used to simplify the use of that table:
* `(int)id user_exists((char[24])user)` returns the id of the given username
* `(void) create_account((char[24])user, (char[32])pass)` creates an entry in table with the given username and password (must be in SHA2). It creates a new salt and applies it to the password before storing it in the table.

## Table characters
The table characters contains all of the existing characters. It holds the stats, the name, race, level, job and everything that a character needs, except items. This table cascade delete every item, whishlist, friends.
There are a couple of stored procedures to simplify the table usage:
* `(bool) character_exists((char[24])name)` returns 1 of the character exists, else 0
* `(void) create_char((char[24])name, (int)userId, (int)race, (int)face, (int)hair, (int)stone)` creates a character, assigning it a charId and a basic set of equipment (the adventurer's weapon and the adventurer's clothes)
* `(void) delete_character((int)charId, (char[24])name)` deletes a character
* `(character row) get_character((int)charId)` gets a character (it's basically a `SELECT * FROM characters WHERE id = charId`)
* `(character rows) get_character_list((int) userId)` gets the list of characters for a given user (account)

`factionid` is the character's union and `faction_points1` to `faction_points10` its points with each of the ten unions (abilities 81 to 90 to quests).

## Table friends
The table friends holds the friend list of each character. One row is equivalent to one 1-1 relationship between two characters. That table is not yet used in the project. This table is 

## Table hotbar
A character's hotbar: one row per slot that holds an icon (`slot` 0-31), with its kind (`type`: 1 item, 2 command, 3 skill, 4 emote, 5 dialog, 6 clan skill) and `slot_id` (the inventory or skill slot, or the command, emote or dialog it stands for). Saved with the character; the rows go with it.

## Table inventory
The inventory table holds all of the inventory for all characters. Each entry is based on an item of the game data (`item_db.json`), but can contain changes specific to the item. This allow us to compress as much as possible the item data. For example, the refine level of an item is stored in the inventory table, but the name is not.
An item's `life` (0 to 1000: worn equipment wears, mending restores it) and whether its option is `appraised` are kept too.
There are a number of stored procedures:
* `(inventory rows) get_equipped((int)charId)` returns the list of equipped items
* `(inventory rows) get_inventory((int)charId)` returns all of the inventory of the character

## Tables bank and storage
The account's bank, as in the original: `bank` holds its money, its password's argon2id hash (a PHC string, never the password) and `holder`, the character holding it. The map server claims it for the character that opens it; another character of the account gets it only once the holder is on no map (no session names it). Only the holder writes it, with the character. `storage` holds its items by account and bank slot (0-119 the bank's own, 120-159 the extra tab).

## Table wishlist
The wishlist table holds the wishlist information for each character. The table is similar to the inventory table.

## Tabke list_clan
This table holds all of the created clans and their information.

## Table party
This table holds all of the information about current parties, in the even that the server goes down, the party can be restored (not currently implemented).

## Table login_tokens
One-time login tokens made by `LoginServer --make_token USER`: the SHA-256 of each token, its account, when it expires and whether it was used.

## Table npc_variable
The quest variables of the townspeople, by NPC id: a JSON array of twenty (`MAX_OBJ_VAR_CNT`), the first their status. Each map server saves the ones it changed, every five minutes and when it stops, and reads them all back when it starts. An NPC without a row has all twenty at 0.

## Table quest_data
A character's quests and the variables quest triggers keep for it, the fields of PAKWC_QUEST_DATA, as JSON (`episodes`, `jobs`, `planets`, `unions`, `switches` and `quests`, each quest with its `slot`, `id`, `expires`, `vars`, `switches` and `items`). A character without a row has no quests. Saved with the character.

## Table schema_version
The numbers of the `updates/` the database has (see Updates above).

## Table sessions
This table holds the unique session token per logged-in account. This token exists to make sure that the account isn't logged-in more than once. It also contains some metadata for the node server. This token is deleted when the client disconnects or in the event of an outage.

## Table skill
This table holds all of the skills for each character: the skill row (`id`), its `level` and its `slot` in the skill window (0-119, 30 a page). A NULL slot (the start skills the character server gives) is placed by the map server on the first free slot of the skill's page. Saved with the character.

## Table skill_db
This table holds all of the information regarding each skill.

## Table storage
This table holds the storage items for each character.
