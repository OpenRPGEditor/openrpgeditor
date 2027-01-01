#pragma once
#include "Database/EventCommands/IEventCommand.hpp"
#include <format>

struct SetEventLocationCommand final : IEventCommand {
  SetEventLocationCommand() = default;
  explicit SetEventLocationCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~SetEventLocationCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Set_Event_Location;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<SetEventLocationCommand>(*this);
  }

  void visitReferences(CommandReference& ref) override {
    ref.field(SearchType::Event, event);
    if (mode == TransferMode::Exchange_With_Another_Event) {
      ref.field(SearchType::Event, x);
    } else if (mode == TransferMode::Variable_Designation) {
      ref.field(SearchType::Variable, x);
      ref.field(SearchType::Variable, y);
    }
  }

  TransferMode mode = TransferMode::Direct;
  int event{0};
  int x{0};
  int y{0};
  Direction direction = Direction::Retain;

private:
  // Exchange ignores Y. Preserve the original padding and optional facing on round trips.
  bool m_omitY{};
  bool m_nullY{};
  bool m_omitDirection{};
};
