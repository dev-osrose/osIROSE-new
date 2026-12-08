-- One-time login tokens (LoginServer --make_token USER).
CREATE TABLE `login_tokens` (
  `token_hash` char(64) NOT NULL,
  `account_id` int(11) unsigned NOT NULL,
  `expires_at` datetime NOT NULL,
  `used` tinyint(1) NOT NULL DEFAULT '0',
  PRIMARY KEY (`token_hash`),
  KEY `account_id` (`account_id`),
  CONSTRAINT `login_tokens_account` FOREIGN KEY (`account_id`) REFERENCES `accounts` (`id`) ON DELETE CASCADE
) ENGINE=InnoDB DEFAULT CHARSET=utf8;
