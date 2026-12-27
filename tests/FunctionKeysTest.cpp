#include "Editor/App/FunctionKeys.hpp"

#include "glacier/core/Action.hpp"
#include "glacier/core/Keyboard.hpp"
#include "glacier/render/platform/RenderWindow.hpp"

#include <initializer_list>
#include <string>

int main() {
  using glacier::Key;
  using glacier::KeyModifier;
  using enum glacier::render::InputEventType;
  editor::FunctionKeys keys;
  glacier::Action database("Database");
  glacier::Action runtime("NW.js");
  glacier::Action references("Find References");
  glacier::Action plugins("Plugin Manager");
  keys.bind(Key::F9, database);
  keys.bind(Key::F11, runtime);
  keys.bind(Key::F4, references);
  keys.bind(Key::F10, plugins);
  keys.bind(Key::Unknown, plugins);
  keys.bind(Key::Menu, plugins);

  glacier::render::InputEvent event{.type = KeyFunction, .key = Key::F9};
  if (database.shortcut() != "F9" || keys.find(event) != &database) {
    return 1;
  }

  database.setEnabled(false);
  if (keys.find(event) != nullptr) {
    return 2;
  }

  event = {.type = KeyFunction, .key = Key::F11};
  if (runtime.shortcut() != "F11" || keys.find(event) != &runtime) {
    return 3;
  }

  for (const auto modifier : {KeyModifier::Control, KeyModifier::Alt, KeyModifier::Shift, KeyModifier::Meta, KeyModifier::AltGr}) {
    event.setModifiers(modifier);
    if (keys.find(event) != nullptr) {
      return 4;
    }
  }

  if (keys.find({.type = KeyMenu}) != nullptr || keys.find({.type = KeyMenu, .key = Key::Menu}) != nullptr || keys.find({.type = KeyFindNext, .key = Key::F3}) != nullptr ||
      keys.find({.type = KeyFunction, .key = Key::F12}) != nullptr) {
    return 5;
  }

  event = {.type = KeyMenu, .key = Key::F10};
  if (plugins.shortcut() != "F10" || keys.find(event) != &plugins) {
    return 6;
  }

  event.setModifiers(KeyModifier::Shift);
  if (keys.find(event) != nullptr || references.shortcut() != "F4" || keys.find({.type = KeyFunction, .key = Key::F4}) != &references) {
    return 7;
  }

  return 0;
}
