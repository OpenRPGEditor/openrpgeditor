#pragma once
#include "Database/Database.hpp"
#include "Database/EventCommands/MovementRoute/IMovementRouteStep.hpp"
#include <format>

struct MovementScriptCommand final : IMovementRouteStep {
  MovementScriptCommand() = default;
  explicit MovementScriptCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~MovementScriptCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Script_del_Movement;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<MovementScriptCommand>(*this);
  }

  std::string script;

  [[nodiscard]] std::vector<std::string> stringValues() const override {
    return {script};
  }

  [[nodiscard]] std::vector<std::string> stringValueNames() const override {
    return {"script"};
  }

  [[nodiscard]] bool hasStringValues() const override {
    return true;
  }

  void visitReferences(CommandReference& ref) override {
    ref.script(script);
  }
};
