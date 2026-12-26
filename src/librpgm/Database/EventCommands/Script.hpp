#pragma once
#include "Database/Database.hpp"
#include "Database/EventCommands/CloneContinuations.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include <format>

struct NextScriptCommand final : IEventCommand {
  NextScriptCommand() = default;
  explicit NextScriptCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~NextScriptCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Next_Script;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<NextScriptCommand>(*this);
  }

  std::string script;

  void visitReferences(CommandReference& ref) override {
    ref.script(script);
  }
};

struct ScriptCommand final : IEventCommand {
  ScriptCommand() = default;
  explicit ScriptCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~ScriptCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Script;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    auto result = std::make_shared<ScriptCommand>(*this);
    rpgm::cloneContinuations(result->moreScript);
    return result;
  }

  void addText(NextScriptCommand* text) {
    moreScript.emplace_back(text);
  }

  [[nodiscard]] std::vector<std::string> stringValues() const override {
    std::string result = script;
    for (const auto& nextCmd : moreScript) {
      result += (!result.empty() ? "\n" : "") + nextCmd->script;
    }

    return {result};
  }

  [[nodiscard]] std::vector<std::string> stringValueNames() const override {
    return {"script"};
  }

  [[nodiscard]] bool hasStringValues() const override {
    return true;
  }

  std::string script;
  std::vector<std::shared_ptr<NextScriptCommand>> moreScript;

  void visitReferences(CommandReference& ref) override {
    ref.script(script);
    ref.children(moreScript);
  }
};
