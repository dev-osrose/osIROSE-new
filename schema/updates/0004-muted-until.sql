-- Until when a GM's /mute keeps the character's chat from going anywhere;
-- NULL when not muted.
ALTER TABLE `characters`
  ADD COLUMN `muted_until` datetime DEFAULT NULL COMMENT 'No chat until then (a GM''s /mute)' AFTER `delete_date`;
