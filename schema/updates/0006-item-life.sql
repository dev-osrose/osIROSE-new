-- An item's life (0 to 1000: worn equipment wears, mending brings it back)
-- and whether its option is appraised; both were lost at each save (every
-- item came back at full life, appraised).
ALTER TABLE `inventory`
  ADD COLUMN `life` smallint(5) unsigned NOT NULL DEFAULT '1000' AFTER `durability`,
  ADD COLUMN `appraised` tinyint(1) NOT NULL DEFAULT '1' AFTER `life`;
