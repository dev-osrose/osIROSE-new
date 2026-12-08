-- Where on revive_map a character gets up when it picks its saved place
-- (PAKCS_REVIVE_SET_POS); NULL until it saves one.
ALTER TABLE `characters`
  ADD COLUMN `revive_x` float DEFAULT NULL AFTER `revive_map`,
  ADD COLUMN `revive_y` float DEFAULT NULL AFTER `revive_x`;
