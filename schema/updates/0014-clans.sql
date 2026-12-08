-- Clans kept as the original's: a clan's money, its name taken once (any
-- case), the slogan and notice as long as the original's (128 and 368
-- characters), a new clan at level 1 with no points. Members stay on
-- characters (clanid, clan_rank, clan_contribution).
ALTER TABLE `list_clan`
  MODIFY `cp` int(11) DEFAULT '0',
  MODIFY `grade` int(11) DEFAULT '1',
  ADD COLUMN `money` bigint(20) NOT NULL DEFAULT '0' AFTER `grade`,
  MODIFY `slogan` varchar(128) DEFAULT NULL,
  MODIFY `news` varchar(368) DEFAULT NULL,
  ADD UNIQUE KEY `list_clan_name_UNIQUE` (`name`);
