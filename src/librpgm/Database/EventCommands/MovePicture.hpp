#ifndef RPGM_DATABASE_EVENT_COMMANDS_MOVE_PICTURE_HPP
#define RPGM_DATABASE_EVENT_COMMANDS_MOVE_PICTURE_HPP

#include "Database/EventCode.hpp"
#include "Database/EventCommands/CommandReference.hpp"
#include "Database/EventCommands/IEventCommand.hpp"
#include "Database/Globals.hpp"
#include "Database/PictureEasing.hpp"
#include <memory>
#include <nlohmann/json.hpp> // IWYU pragma: keep
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>

struct MovePictureCommand final : IEventCommand {
  MovePictureCommand() = default;
  explicit MovePictureCommand(const std::optional<int>& indent, const nlohmann::ordered_json& parameters);
  ~MovePictureCommand() override = default;

  [[nodiscard]] EventCode code() const override {
    return EventCode::Move_Picture;
  }

  void serializeParameters(nlohmann::ordered_json& out) const override;
  [[nodiscard]] std::string stringRep(const Database& db, bool colored = true) const override;

  [[nodiscard]] std::shared_ptr<IEventCommand> clone() const override {
    return std::make_shared<MovePictureCommand>(*this);
  }

  int picture{1};
  nlohmann::ordered_json reserved = 0;
  PictureOrigin origin = PictureOrigin::Upper_Left;
  PictureDesignationSource pictureLocation = PictureDesignationSource::Direct_designation;
  int x{1};
  int y{1};
  int width{100};
  int height{100};
  int opacity{255};
  Blend blendMode = Blend::Normal;
  int duration{60};
  bool waitForCompletion{false};
  std::optional<PictureEasing> easing;

  void visitReferences(CommandReference& ref) override {
    ref.field(SearchType::PictureId, picture);

    if (pictureLocation == PictureDesignationSource::Designation_with_variables) {
      ref.field(SearchType::Variable, x);
      ref.field(SearchType::Variable, y);
    }
  }
};

#endif
