#pragma once
#include "Database/EventCode.hpp"
#include "Database/EventCommands/CommandReference.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/Globals.hpp"
#include <cstdint>
#include <magic_enum/magic_enum.hpp>
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>

struct ForceActionCommand final : IEventCommand {
  ForceActionCommand() = default;
  explicit ForceActionCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~ForceActionCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Force_Action;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<ForceActionCommand>(*this);
  }

  enum class Target : std::int8_t {
    Last = -2,
    Random = -1,
    Index = 0,
  };

  SubjectComparisonSource sourceComparison{SubjectComparisonSource::Enemy};
  int source{};
  int skill{1};
  int target{magic_enum::enum_integer(Target::Random)};

  void visitReferences(CommandReference& ref) override {
    if (sourceComparison == SubjectComparisonSource::Actor) {
      ref.field(SearchType::Actor, source);
    }

    ref.field(SearchType::Skill, skill);
  }
};
