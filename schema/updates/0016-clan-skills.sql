-- A clan's skills (the original's 20 slots in tblWS_CLAN), in the order
-- they were learned: each until `expires` (seconds since 1970; 0 for good).
CREATE TABLE `clan_skills` (
  `clan_id` int(11) NOT NULL,
  `slot` tinyint(3) unsigned NOT NULL,
  `skill` smallint(6) NOT NULL,
  `expires` int(11) unsigned NOT NULL DEFAULT '0',
  PRIMARY KEY (`clan_id`,`slot`),
  CONSTRAINT `clan_skills_clan` FOREIGN KEY (`clan_id`) REFERENCES `list_clan` (`id`) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8;
