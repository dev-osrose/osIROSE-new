-- Where each skill sits in the skill window (0-119); NULL for skills kept
-- before slots were (and the start skills), which the map server places on
-- the first free slot of their page. Skills were never saved before.
ALTER TABLE `skill`
  ADD COLUMN `slot` smallint(5) unsigned DEFAULT NULL AFTER `level`;
