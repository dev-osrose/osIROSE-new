-- A friends list holds many friends: the key is the pair, not the character
-- (PRIMARY KEY (char_id) allowed one friend each). A character deleted goes
-- from the lists it was on too.
ALTER TABLE `friends`
  DROP PRIMARY KEY,
  ADD PRIMARY KEY (`char_id`, `friend_id`),
  DROP KEY `char_id_idx`,
  ADD KEY `friend_id_idx` (`friend_id`),
  ADD CONSTRAINT `friendid` FOREIGN KEY (`friend_id`) REFERENCES `characters` (`id`) ON DELETE CASCADE;
