#pragma once

namespace Component {
// Where on its saved revive map (Position::spawn) a character gets up again
// when it picks the saved place (PAKCS_REVIVE_SET_POS, the original's
// m_PosREVIVE). None until it saves one.
struct RevivePoint {
  float x;
  float y;
};
}  // namespace Component
