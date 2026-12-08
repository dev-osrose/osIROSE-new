#pragma once

#include <optional>
#include <string_view>

// Whether a client joining a map comes from another map (a teleport across
// maps), going by its session's world address: then it already has its
// character and gets only where it lands. "Return to Select Menu" leaves it
// empty: the next join is a fresh one.
inline bool switching_maps(std::optional<std::string_view> world_ip) { return world_ip && !world_ip->empty(); }
