-- The hotbar: what each of a character's 32 slots holds (an item, skill,
-- emote... and which). It was never saved: every login came back empty.
CREATE TABLE `hotbar` (
  `char_id` int(11) unsigned NOT NULL,
  `slot` tinyint(3) unsigned NOT NULL,
  `type` tinyint(3) unsigned NOT NULL,
  `slot_id` smallint(5) unsigned NOT NULL,
  PRIMARY KEY (`char_id`,`slot`),
  CONSTRAINT `hotbar_character` FOREIGN KEY (`char_id`) REFERENCES `characters` (`id`) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8;
