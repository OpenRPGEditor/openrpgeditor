#pragma once
#include "Database/Database.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/Globals.hpp"
#include <array>
#include <cstdint>
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp> // IWYU pragma: keep
#include <nlohmann/json_fwd.hpp>
#include <utility>

struct ConditionalBranchCommand final : IEventCommand {
  enum class ButtonState : std::uint8_t {
    Pressed,
    Triggered,
    Repeated,
  };

  using Defaults = std::array<nlohmann::ordered_json, magic_enum::enum_integer(ConditionType::Vehicle) + 1>;
  [[nodiscard]] static const Defaults& defaultParameters();

  ConditionalBranchCommand() = default;
  explicit ConditionalBranchCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~ConditionalBranchCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Conditional_Branch;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<ConditionalBranchCommand>(*this);
  }

  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;
  [[nodiscard]] std::string conditionalFormat(const std::string& text, bool colored) const;

  [[nodiscard]] constexpr bool collapsable() const override {
    return true;
  }

  [[nodiscard]] bool isCollapsed() const override {
    return m_collapsed;
  }

  void setCollapsed(const bool collapsed) override {
    m_collapsed = collapsed;
  }

  bool isPartner(const EventCode code, const std::optional<int>& codeIndent) override {
    if (!codeIndent) {
      return false;
    }

    return (code == EventCode::Else || code == EventCode::End) && *codeIndent == indent();
  }

  bool isTerminatingPartner(const EventCode code, const std::optional<int>& codeIndent) const override {
    if (!codeIndent) {
      return false;
    }
    return (code == EventCode::End) && *codeIndent == indent();
  }

  [[nodiscard]] constexpr int partnerCount() const override {
    return 2;
  }

  [[nodiscard]] constexpr bool hasPartner() const override {
    return true;
  }

  [[nodiscard]] constexpr bool isParent() const override {
    return true;
  }

  void visitReferences(CommandReference& ref) override;

  ConditionType type{};

  struct {
    int switchIdx{1};
    ValueControl checkIfOn = ValueControl::ON;
  } globalSwitch{};

  struct {
    int id{};
    VariableComparisonSource source{};
    VariableComparisonType comparison{};

    int constant{};
    int otherId{};
  } variable{};

  struct {
    ValueControl checkIfOn;
  } selfSwitch{};

  struct {
    TimerComparisonType comparison{};
    int sec{};
  } timer{};

  struct {
    int id{};
    ActorConditionType type{};
    int checkId{};
  } actor{};

  struct {
    int id{};
    EnemyConditionType type{};
    int stateId{}; // For "State" condition
  } enemy;

  struct {
    int id{};
    Direction facing{};
  } character{};

  struct {
    VehicleType id{};
  } vehicle;

  struct {
    GoldComparisonType type{};
    int value{};
  } gold{};

  struct {
    int id{};
  } item{};

  /* For Weapon and Armor conditions */
  struct {
    int equipId{};
    bool includeEquipment{};
  } equip{};

  Button button{Button::OK};
  std::string selfSw; // A, B, C, D
  std::string name;
  std::string script;

  bool m_collapsed{false};
  int m_troopId{0};

  [[nodiscard]] std::vector<std::string> stringValues() const override {
    if (type == ConditionType::Script) {
      return {script};
    }

    if (type == ConditionType::Actor && (actor.type == ActorConditionType::Name || actor.type == ActorConditionType::In_The_Party)) {
      return {name};
    }

    return {};
  }

  [[nodiscard]] std::vector<std::string> stringValueNames() const override {
    if (type == ConditionType::Script) {
      return {"script"};
    }

    if (type == ConditionType::Actor && (actor.type == ActorConditionType::Name || actor.type == ActorConditionType::In_The_Party)) {
      return {"name"};
    }

    return {};
  }

  [[nodiscard]] bool hasStringValues() const override {
    return type == ConditionType::Script || (type == ConditionType::Actor && (actor.type == ActorConditionType::Name || actor.type == ActorConditionType::In_The_Party));
  }
};

struct ElseCommand final : IEventCommand {
  ElseCommand() = default;

  explicit ElseCommand(const std::optional<int>& indent)
  : IEventCommand(indent) {}

  ~ElseCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Else;
  }

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<ElseCommand>(*this);
  }

  [[nodiscard]] constexpr bool collapsable() const override {
    return true;
  }

  [[nodiscard]] bool isCollapsed() const override {
    return m_collapsed;
  }

  [[nodiscard]] bool isCollapseEnd() const override {
    return false;
  }

  void setCollapsed(const bool collapsed) override {
    m_collapsed = collapsed;
  }

  bool isPartner(const EventCode code, const std::optional<int>& codeIndent) override {
    if (!codeIndent) {
      return false;
    }

    return (code == EventCode::Conditional_Branch || code == EventCode::End) && *codeIndent == indent();
  }

  bool isTerminatingPartner(const EventCode code, const std::optional<int>& codeIndent) const override {
    if (!codeIndent) {
      return false;
    }
    return (code == EventCode::End) && *codeIndent == indent();
  }

  [[nodiscard]] constexpr bool hasPartner() const override {
    return true;
  }

  [[nodiscard]] constexpr int partnerCount() const override {
    return 2;
  }

  [[nodiscard]] bool reverseSelection() const override {
    return m_reverseSelection;
  }

  void setReverseSelection(const bool reverseSelection) override {
    m_reverseSelection = reverseSelection;
  }

  bool m_reverseSelection = false;
  bool m_collapsed{false};
};