-- The quest variables of the townspeople (MAX_OBJ_VAR_CNT, the first their
-- status), by NPC id, as a JSON array of twenty: quests and their triggers
-- keep state on them, which a restart used to lose. Each map server saves
-- those it changed and reads them all back when it starts.
CREATE TABLE `npc_variable` (
  `npc_id` smallint(5) unsigned NOT NULL,
  `vars` varchar(255) NOT NULL,
  PRIMARY KEY (`npc_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8;
