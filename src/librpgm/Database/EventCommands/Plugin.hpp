#pragma once
#include "Database/EventCommands/IEventCommand.hpp"
#include <format>

struct PluginCommandMV : IEventCommand {
  PluginCommandMV() = default;
  explicit PluginCommandMV(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~PluginCommandMV() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Plugin_Command_del_MV;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<PluginCommandMV>(*this);
  }

  [[nodiscard]] std::vector<std::string> stringValues() const override {
    return {command};
  }

  [[nodiscard]] std::vector<std::string> stringValueNames() const override {
    return {"command"};
  }

  [[nodiscard]] bool hasStringValues() const override {
    return true;
  }

  std::string command;
};

/**
 * One line MZ's editor shows under a plugin command, as "Text = Hello" for each argument (code 657). The game ignores
 * them; they're written from the arguments when the command is edited.
 */
struct NextPluginCommandMZ final : IEventCommand {
  NextPluginCommandMZ() = default;
  explicit NextPluginCommandMZ(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~NextPluginCommandMZ() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Next_PluginMZ_Command;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<NextPluginCommandMZ>(*this);
  }

  std::string text;
};

/**
 * An MZ plugin command (code 357): a command a game plugin declares with @command and registers with
 * PluginManager.registerCommand(), and the arguments it's given, by name. Arguments are kept as the game gets them,
 * as strings, with lists and structs as JSON text.
 */
struct PluginCommandMZ final : IEventCommand {
  PluginCommandMZ() = default;
  explicit PluginCommandMZ(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  PluginCommandMZ(const PluginCommandMZ& other);
  PluginCommandMZ& operator=(const PluginCommandMZ& other);
  ~PluginCommandMZ() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Plugin_Command_del_MZ;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<PluginCommandMZ>(*this);
  }

  [[nodiscard]] std::vector<std::string> stringValues() const override;
  [[nodiscard]] std::vector<std::string> stringValueNames() const override;

  [[nodiscard]] bool hasStringValues() const override {
    return true;
  }

  [[nodiscard]] std::string argument(const std::string& name) const;
  void setArgument(const std::string& name, const std::string& value);
  // Replaces the lines shown under the command
  void setLines(const std::vector<std::string>& lines);

  void addLine(NextPluginCommandMZ* line) {
    lines.emplace_back(line);
  }

  // Its lines move with it
  void setIndent(int indent) override;

  // The plugin's file name, without .js
  std::string pluginName;
  std::string commandName;
  // The command's @text, as it was when the command was made
  std::string commandText;
  nlohmann::ordered_json arguments = nlohmann::ordered_json::object();
  std::vector<std::shared_ptr<NextPluginCommandMZ>> lines;
};
