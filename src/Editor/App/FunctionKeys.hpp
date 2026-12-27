#ifndef ORE_EDITOR_APP_FUNCTION_KEYS_HPP
#define ORE_EDITOR_APP_FUNCTION_KEYS_HPP

#include "glacier/core/Action.hpp"
#include "glacier/core/Keyboard.hpp"
#include "glacier/render/platform/RenderWindow.hpp"

#include <map>

namespace editor {
class FunctionKeys {
public:
  void bind(glacier::Key key, glacier::Action& action) {
    if (!glacier::isFunctionKey(key)) {
      return;
    }

    action.setShortcut(key);
    m_actions.insert_or_assign(key, &action);
  }

  [[nodiscard]] glacier::Action* find(const glacier::render::InputEvent& event) const {
    using enum glacier::render::InputEventType;
    if (event.modifiers() != glacier::KeyModifier::NoModifier) {
      return nullptr;
    }

    // F10 falls through to the menu if the editor has no enabled binding.
    if (event.type != KeyFunction && (event.type != KeyMenu || event.key != glacier::Key::F10)) {
      return nullptr;
    }

    const auto binding = m_actions.find(event.key);
    if (binding == m_actions.end() || !binding->second->isEnabled()) {
      return nullptr;
    }

    return binding->second;
  }

private:
  std::map<glacier::Key, glacier::Action*> m_actions;
};
} // namespace editor

#endif
