#include "Editor/Events/Commands/Dialog_FadeoutScreen.hpp"
#include <tuple>

std::tuple<bool, bool> Dialog_FadeoutScreen::draw() {
  if (isOpen()) {
    setOpen(false);
    m_confirmed = true;
  }
  return std::make_tuple(!m_open, m_confirmed);
}
