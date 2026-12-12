#include "Editor/Events/Commands/Dialog_GameOver.hpp"

#include "Editor/App/Log.hpp"

#include <tuple>

std::tuple<bool, bool> Dialog_GameOver::draw() {
  if (isOpen()) {
    setOpen(false);
    m_confirmed = true;
  }
  return std::make_tuple(!m_open, m_confirmed);
}
