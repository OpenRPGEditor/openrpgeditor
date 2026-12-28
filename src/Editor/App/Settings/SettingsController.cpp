#include "Editor/App/Settings/SettingsController.hpp"

#include "glacier/core/Settings.hpp"
#include "glacier/widgets/dialogs/DialogButtonBox.hpp"

#include <array>
#include <charconv>
#include <cstddef>
#include <optional>
#include <system_error>

namespace editor {
namespace {
int integer(const glacier::Settings& settings, const char* key, int fallback, int low, int high) {
  const auto value = settings.value(key);
  int parsed = 0;
  const auto result = std::from_chars(value.data(), value.data() + value.size(), parsed);
  if (result.ec != std::errc{} || result.ptr != value.data() + value.size() || parsed < low || parsed > high) {
    return fallback;
  }

  return parsed;
}
} // namespace

Preferences::Preferences() {
  for (const auto& field : FIELDS) {
    checked.at(field.option) = field.enabled;
  }
}

Preferences Preferences::read(const glacier::Settings& settings) {
  Preferences result;
  for (const auto& field : FIELDS) {
    result.checked.at(field.option) = integer(settings, field.key, field.enabled ? 1 : 0, 0, 1) != 0;
  }

  result.buttonSize = integer(settings, "toolbar_button_size", result.buttonSize, 20, 64);
  result.scale = integer(settings, "ui_scale", 100, 50, 200);
  if (const auto family = settings.value("ui_font"); !family.empty()) {
    result.uiFont = family;
  }

  if (const auto family = settings.value("command_font"); !family.empty()) {
    result.commandFont = family;
  }

  result.uiFontSize = integer(settings, "ui_font_size", result.uiFontSize, 8, 32);
  result.commandFontSize = integer(settings, "command_font_size", result.commandFontSize, 8, 32);
  result.alignment = integer(settings, "dialog_alignment", 0, 0, 3);
  return result;
}

void Preferences::write(glacier::Settings& settings) const {
  for (const auto& field : FIELDS) {
    settings.setValue(field.key, checked.at(field.option));
  }

  settings.setValue("toolbar_button_size", buttonSize);
  settings.setValue("ui_font", uiFont);
  settings.setValue("ui_font_size", uiFontSize);
  settings.setValue("command_font", commandFont);
  settings.setValue("command_font_size", commandFontSize);
  settings.setValue("ui_scale", scale);
  settings.setValue("dialog_alignment", alignment);
}

std::optional<glacier::DialogAlignment> Preferences::buttonAlignment(int alignment) {
  constexpr std::array choices{glacier::DialogAlignment::Left, glacier::DialogAlignment::Center, glacier::DialogAlignment::Right};
  if (alignment >= 1 && alignment <= 3) {
    return choices.at(static_cast<std::size_t>(alignment - 1));
  }

  return {};
}

void Preferences::applyAlignment() const {
  glacier::DialogButtonBox::setUserAlignment(buttonAlignment(alignment));
}

void SettingsController::open(const Preferences& current) {
  m_baseline = current;
}

bool SettingsController::modified(const Preferences& draft) const {
  return draft != m_baseline;
}

bool SettingsController::apply(const Preferences& draft) {
  if (!modified(draft)) {
    return false;
  }

  m_baseline = draft;
  return true;
}

void SettingsController::setAppliedVSync(bool enabled) {
  m_baseline.checked.at(Preferences::VSync) = enabled;
}

bool SettingsController::enabled(Preferences::Option option, const Preferences& draft) {
  switch (option) {
  case Preferences::Light:
    return !draft.checked.at(Preferences::SystemColors);
  case Preferences::Dotted:
  case Preferences::Rounded:
    return draft.checked.at(Preferences::Guides);
  default:
    return true;
  }
}
} // namespace editor
