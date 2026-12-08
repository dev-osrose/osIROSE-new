-- Clan marks: the master's upload kept as sent (gzipped, at most 1000
-- bytes), with back 0 and logo its CRC, and when it was uploaded (seconds
-- since 1970) for the cooldown between uploads.
ALTER TABLE `list_clan`
  ADD COLUMN `mark` blob DEFAULT NULL AFTER `back`,
  ADD COLUMN `mark_at` bigint(20) DEFAULT NULL AFTER `mark`;
