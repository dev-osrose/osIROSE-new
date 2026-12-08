-- A character's quests and the variables quest triggers keep for it (the
-- fields of PAKWC_QUEST_DATA), as JSON. They were never kept: every login
-- came back with no quests.
CREATE TABLE `quest_data` (
  `char_id` int(11) unsigned NOT NULL,
  `data` longtext NOT NULL,
  PRIMARY KEY (`char_id`),
  CONSTRAINT `quest_data_character` FOREIGN KEY (`char_id`) REFERENCES `characters` (`id`) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8;
