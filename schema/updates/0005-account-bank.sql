-- The bank is the account's, as in the original: any of its characters
-- opens it, one at a time (`holder`, the character holding it). Its
-- password is kept as an argon2id hash, never as given. The old `storage`
-- table (an owner per row, never read or written) gives way to the bank's
-- items, by account and bank slot.
DROP TABLE IF EXISTS `storage`;
CREATE TABLE `storage` (
  `account_id` int(11) unsigned NOT NULL,
  `slot` smallint(5) unsigned NOT NULL,
  `itemtype` tinyint(3) unsigned NOT NULL,
  `itemid` smallint(5) unsigned NOT NULL,
  `amount` int(11) unsigned NOT NULL DEFAULT '1',
  `refine` tinyint(3) unsigned NOT NULL DEFAULT '0',
  `durability` tinyint(3) unsigned NOT NULL DEFAULT '0',
  `life` smallint(5) unsigned NOT NULL DEFAULT '0',
  `gem_opt` smallint(5) unsigned NOT NULL DEFAULT '0',
  `socket` tinyint(1) NOT NULL DEFAULT '0',
  `appraised` tinyint(1) NOT NULL DEFAULT '0',
  PRIMARY KEY (`account_id`,`slot`),
  CONSTRAINT `storage_account` FOREIGN KEY (`account_id`) REFERENCES `accounts` (`id`) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8;
CREATE TABLE `bank` (
  `account_id` int(11) unsigned NOT NULL,
  `money` bigint(20) NOT NULL DEFAULT '0',
  `password` varchar(128) DEFAULT NULL COMMENT 'argon2id hash (PHC string); never the password',
  `holder` int(11) unsigned DEFAULT NULL COMMENT 'The character holding it; NULL when none',
  PRIMARY KEY (`account_id`),
  CONSTRAINT `bank_account` FOREIGN KEY (`account_id`) REFERENCES `accounts` (`id`) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8;
