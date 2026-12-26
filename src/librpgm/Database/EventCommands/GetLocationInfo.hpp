#pragma once
#include "Database/EventCommands/IEventCommand.hpp"
#include <format>

struct GetLocationInfoCommand final : IEventCommand {
  GetLocationInfoCommand() = default;
  explicit GetLocationInfoCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~GetLocationInfoCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Get_Location_Info;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<GetLocationInfoCommand>(*this);
  }

  void visitReferences(CommandReference& ref) override {
    ref.field(SearchType::Variable, variable);
    if (source == LocationSource::Designation_with_variables) {
      ref.field(SearchType::Variable, x);
      ref.field(SearchType::Variable, y);
    } else if (source == LocationSource::Character) {
      ref.field(SearchType::Event, x);
    }
  }

  int variable{1};
  TileType type{};
  LocationSource source{};
  int x{};
  int y{};
};
