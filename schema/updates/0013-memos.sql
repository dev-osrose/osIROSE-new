-- Memos left for a character (the original's tblWS_MEMO): its client asks
-- for them after login and each one is deleted once sent. `date` is in the
-- client's seconds since 2000-01-01; the sender by its name as it was.
CREATE TABLE `memos` (
  `id` int(11) unsigned NOT NULL AUTO_INCREMENT,
  `char_id` int(11) unsigned NOT NULL,
  `date` int(11) unsigned NOT NULL,
  `sender` varchar(24) NOT NULL,
  `message` varchar(800) NOT NULL,
  PRIMARY KEY (`id`),
  KEY `memos_char_id_idx` (`char_id`),
  CONSTRAINT `memos_character` FOREIGN KEY (`char_id`) REFERENCES `characters` (`id`) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8;
