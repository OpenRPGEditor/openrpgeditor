#pragma once
#include "Database/EventCommands/CloneContinuations.hpp"
#include "Database/EventCommands/MovementRoute/IMovementRouteStep.hpp"
#include "Database/MovementRoute.hpp"
#include <format>

struct MovementRouteStepCommand final : IEventCommand {
  MovementRouteStepCommand() = default;
  explicit MovementRouteStepCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);

  explicit MovementRouteStepCommand(const std::optional<int>& indent)
  : IEventCommand(indent) {}

  ~MovementRouteStepCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Movement_Route_Step;
  }

  std::shared_ptr<IEventCommand> step;

  void visitReferences(CommandReference& ref) override {
    if (step) {
      ref.child(*step);
    }
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    auto result = std::make_shared<MovementRouteStepCommand>(*this);
    if (step) {
      result->step = step->clone();
    }

    return result;
  }

  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override {
    return step ? step->stringRep(db, colored) : std::string{};
  }
};

struct SetMovementRouteCommand final : IEventCommand {
  SetMovementRouteCommand() = default;
  explicit SetMovementRouteCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~SetMovementRouteCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Set_Movement_Route;
  }

  std::shared_ptr<IEventCommand> clone() const override {
    auto result = std::make_shared<SetMovementRouteCommand>(*this);
    result->route = route.clone();
    rpgm::cloneContinuations(result->editNodes);
    return result;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  void addStep(MovementRouteStepCommand* step) {
    editNodes.emplace_back(step);
  }

  void visitReferences(CommandReference& ref) override {
    ref.field(SearchType::Event, character);
    // The route list and its 505 display rows are serialized independently.
    if (ref.rowOnly()) {
      // A 505 row already represents the corresponding embedded route step.
      // Keep steps without a display row discoverable on the parent.
      const auto& steps = route.list();
      for (size_t index = 0; index < steps.size(); ++index) {
        if ((index >= editNodes.size() || !editNodes[index]) && steps[index]) {
          ref.child(*steps[index]);
        }
      }
      return;
    }

    ref.children(route.list());
    ref.children(editNodes);
  }

  int character{-1};
  MovementRoute route;
  std::vector<std::shared_ptr<MovementRouteStepCommand>> editNodes;
};
