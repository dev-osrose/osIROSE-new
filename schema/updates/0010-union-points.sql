-- All ten union points (abilities 81 to 90, which quests raise and check);
-- only the first three were kept.
ALTER TABLE `characters`
  ADD COLUMN `faction_points4` int(11) unsigned NOT NULL DEFAULT '0' AFTER `faction_points3`,
  ADD COLUMN `faction_points5` int(11) unsigned NOT NULL DEFAULT '0' AFTER `faction_points4`,
  ADD COLUMN `faction_points6` int(11) unsigned NOT NULL DEFAULT '0' AFTER `faction_points5`,
  ADD COLUMN `faction_points7` int(11) unsigned NOT NULL DEFAULT '0' AFTER `faction_points6`,
  ADD COLUMN `faction_points8` int(11) unsigned NOT NULL DEFAULT '0' AFTER `faction_points7`,
  ADD COLUMN `faction_points9` int(11) unsigned NOT NULL DEFAULT '0' AFTER `faction_points8`,
  ADD COLUMN `faction_points10` int(11) unsigned NOT NULL DEFAULT '0' AFTER `faction_points9`;
