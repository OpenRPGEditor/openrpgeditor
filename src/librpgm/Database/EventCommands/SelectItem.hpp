#pragma once
#include "Database/EventCommands/IEventCommand.hpp"
#include <cstdint>

struct SelectItemCommand final : IEventCommand {
  SelectItemCommand() = default;
  explicit SelectItemCommand(const std::optional<int>& _indent, const nlohmann::ordered_json& parameters);
  ~SelectItemCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Select_Item;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<SelectItemCommand>(*this);
  }

  int item = 1;
  ItemType type = ItemType::Key_Item;

  void visitReferences(CommandReference& ref) override {
    ref.field(SearchType::Variable, item);
  }

private:
  enum class TypeEncoding : std::uint8_t {
    Explicit,
    Omitted,
    Zero,
  };

  TypeEncoding m_encoding{TypeEncoding::Explicit};
};
