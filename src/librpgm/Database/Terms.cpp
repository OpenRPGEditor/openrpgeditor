#include "Database/Terms.hpp"
#include "Database/IModifiable.hpp"
#include "Database/SystemFields.hpp"
#include "Utils/SignalSlot.hpp"
#include "Utils/Translation.hpp"
#include <functional>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <vector>

namespace rpgm {
nlohmann::ordered_json defaultTerms(bool mz) {
  Terms terms;
  terms.basic() = {i18n::tr("Level"), i18n::tr("Lv"), i18n::tr("HP"), i18n::tr("HP"), i18n::tr("MP"), i18n::tr("MP"), i18n::tr("TP"), i18n::tr("TP"), i18n::tr("EXP"), i18n::tr("EXP")};
  terms.params() = {
      i18n::tr("Max HP"),    i18n::tr("Max MP"),  i18n::tr("Attack"), i18n::tr("Defense"), i18n::tr("M.Attack"),
      i18n::tr("M.Defense"), i18n::tr("Agility"), i18n::tr("Luck"),   i18n::tr("Hit"),     i18n::tr("Evasion"),
  };

  // Both engines reserve command IDs 20 and 23.
  terms.commands() = {
      i18n::tr("Fight"),    i18n::tr("Escape"),   i18n::tr("Attack"),  i18n::tr("Guard"),    i18n::tr("Item"),   i18n::tr("Skill"),    i18n::tr("Equip"), i18n::tr("Status"),   i18n::tr("Formation"),
      i18n::tr("Save"),     i18n::tr("Game End"), i18n::tr("Options"), i18n::tr("Weapon"),   i18n::tr("Armor"),  i18n::tr("Key Item"), i18n::tr("Equip"), i18n::tr("Optimize"), i18n::tr("Clear"),
      i18n::tr("New Game"), i18n::tr("Continue"), std::nullopt,        i18n::tr("To Title"), i18n::tr("Cancel"), std::nullopt,         i18n::tr("Buy"),   i18n::tr("Sell"),
  };

  if (mz) {
    terms.messages().setAutosave(i18n::tr("Autosave"));
    terms.messages().setTouchUI(i18n::tr("Touch UI"));
  }

  return terms;
}
} // namespace rpgm

std::vector<std::optional<std::string>>& Terms::basic() {
  return m_basic;
}

const std::vector<std::optional<std::string>>& Terms::basic() const {
  return m_basic;
}

void Terms::setBasic(std::vector<std::optional<std::string>>& value) {
  if (m_basic == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(basic);
  m_basic = value;
  if (!signalsDisabled()) {
    emit_signal(basicModified(), this, value);
  }

  setModified();
}

std::vector<std::optional<std::string>>& Terms::commands() {
  return m_commands;
}

const std::vector<std::optional<std::string>>& Terms::commands() const {
  return m_commands;
}

void Terms::setCommands(std::vector<std::optional<std::string>>& value) {
  if (m_commands == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(commands);
  m_commands = value;
  if (!signalsDisabled()) {
    emit_signal(commandsModified(), this, value);
  }

  setModified();
}

Messages& Terms::messages() {
  return m_messages;
}

const Messages& Terms::messages() const {
  return m_messages;
}

void Terms::setMessages(const Messages& value) {
  if (m_messages == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(messages);
  m_messages = value;
  if (!signalsDisabled()) {
    emit_signal(messagesModified(), this, value);
  }

  setModified();
}

std::vector<std::optional<std::string>>& Terms::params() {
  return m_params;
}

const std::vector<std::optional<std::string>>& Terms::params() const {
  return m_params;
}

void Terms::setParams(std::vector<std::optional<std::string>>& value) {
  if (m_params == value) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(params);
  m_params = value;
  if (!signalsDisabled()) {
    emit_signal(paramsModified(), this, value);
  }

  setModified();
}

void Terms::forEachChild(const std::function<void(IModifiable&)>& visit) {
  visitChildren(visit, m_messages);
}

void Terms::acceptValues() {
  MODIFIABLE_ACCEPT_VALUE(basic);
  MODIFIABLE_ACCEPT_VALUE(commands);
  MODIFIABLE_ACCEPT_VALUE(messages);
  MODIFIABLE_ACCEPT_VALUE(params);
}

void Terms::restoreValues() {
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(basic);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(commands);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(messages);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(params);
}

rpgmutils::signal<void(Terms*, const std::vector<std::optional<std::string>>&)>& Terms::basicModified() {
  if (!m_basicModified) {
    m_basicModified.emplace();
  }

  return *m_basicModified;
}

rpgmutils::signal<void(Terms*, const std::vector<std::optional<std::string>>&)>& Terms::commandsModified() {
  if (!m_commandsModified) {
    m_commandsModified.emplace();
  }

  return *m_commandsModified;
}

rpgmutils::signal<void(Terms*, const Messages&)>& Terms::messagesModified() {
  if (!m_messagesModified) {
    m_messagesModified.emplace();
  }

  return *m_messagesModified;
}

rpgmutils::signal<void(Terms*, const std::vector<std::optional<std::string>>&)>& Terms::paramsModified() {
  if (!m_paramsModified) {
    m_paramsModified.emplace();
  }

  return *m_paramsModified;
}

void to_json(nlohmann::ordered_json& j, const Terms& terms) {
  j = {
      {"basic", terms.m_basic},
      {"commands", terms.m_commands},
      {"messages", terms.m_messages},
      {"params", terms.m_params},
  };
}

void from_json(const nlohmann::ordered_json& j, Terms& terms) {
  terms.m_basic = j.value("basic", terms.m_basic);
  terms.m_commands = j.value("commands", terms.m_commands);
  terms.m_messages = j.value("messages", terms.m_messages);
  terms.m_params = j.value("params", terms.m_params);
}
