#pragma once
#include "Database/EventCommands/CloneContinuations.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include <format>

struct ShopProcessingGoodCommand final : IEventCommand {
  explicit ShopProcessingGoodCommand(const std::optional<int>& indent = std::nullopt)
  : IEventCommand(indent) {}

  ShopProcessingGoodCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);

  ~ShopProcessingGoodCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Shop_Processing_Good;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<ShopProcessingGoodCommand>(*this);
  }

  ShopType type = ShopType::Item;
  int id{1};
  PriceType priceType = PriceType::Standard;
  int price{0};

  void visitReferences(CommandReference& ref) override {
    ref.goods(type, id);
  }
};

struct ShopProcessingCommand final : IEventCommand {
  ShopProcessingCommand() = default;
  explicit ShopProcessingCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);

  ~ShopProcessingCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Shop_Processing;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    auto result = std::make_shared<ShopProcessingCommand>(*this);
    rpgm::cloneContinuations(result->goods);
    return result;
  }

  void setIndent(const int indent) override {
    IEventCommand::setIndent(indent);
    for (const auto& good : goods) {
      good->setIndent(indent);
    }
  }

  void addGood(const std::shared_ptr<ShopProcessingGoodCommand>& good) {
    goods.emplace_back(good);
  }

  ShopType type{};
  int id{0};
  PriceType priceType{};
  int price{};
  bool purchaseOnly{false};
  std::vector<std::shared_ptr<ShopProcessingGoodCommand>> goods;

  void visitReferences(CommandReference& ref) override {
    ref.goods(type, id);
    ref.children(goods);
  }
};