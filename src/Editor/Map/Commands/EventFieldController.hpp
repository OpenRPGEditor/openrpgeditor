#ifndef ORE_EVENT_FIELD_CONTROLLER_HPP
#define ORE_EVENT_FIELD_CONTROLLER_HPP

#include "Database/EventCode.hpp"
#include "Editor/Map/Commands/CharacterTargetsPriv.hpp"
#include "Editor/Map/Commands/CommandReference.hpp"
#include <cstddef>
#include <functional>
#include <string_view>

#include <map>
#include <nlohmann/json.hpp> // IWYU pragma: keep
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace editor {
class ImagePicker;

class EventFieldController final {
  using Json = nlohmann::ordered_json;

public:
  using Option = std::pair<int, std::string>;

  struct Field {
    size_t index;
    std::string label;
    int low;
    int high;
    std::vector<Option> options;
    std::optional<std::string> key;
    std::optional<size_t> component;
    size_t dependents{};
    std::optional<CommandReference::Kind> record;
    Json defaultValue;
    bool literalOptions{};
    bool troopMember{};
  };

  explicit EventFieldController(Json& command)
  : m_command(command) {}

  void setMap(const MapState* map, const Json& event) {
    m_characters.setMap(map, event);
  }

  void setTroopMembers(const std::vector<std::string>& names);
  static void useTargetImages(EventCode code, Json& args);
  void setNumber(const Field& field, int number);
  [[nodiscard]] bool hasCommandImage() const;
  [[nodiscard]] bool hasImage(size_t row) const;
  void openCommandImage(ImagePicker& picker);
  void openImage(size_t row, ImagePicker& picker);
  void acceptImage(const ImagePicker& picker);
  void reset();
  void load(int code, bool mz = false);
  void select(size_t row, size_t option);
  bool edit(size_t row, std::string_view text);
  [[nodiscard]] std::string error() const;

  [[nodiscard]] const std::vector<Field>& fields() const {
    return m_fields;
  }

  [[nodiscard]] CommandReference::Source recordSource(CommandReference::Kind kind) const;
  [[nodiscard]] bool hasSlider(const Field& field) const;
  [[nodiscard]] bool fieldEnabled(const Field& field) const;
  [[nodiscard]] const Json& fieldValue(const Field& field) const;
  [[nodiscard]] Json& parameter(const Field& field) const;

private:
  void rebuild();
  std::reference_wrapper<Json> m_command;
  EventCode m_code{EventCode::Event_Dummy};
  std::vector<Field> m_fields;
  bool m_mz{};
  CharacterTargets m_characters;
  std::vector<std::string> m_members;
  std::optional<size_t> m_image;
  Json m_targetMode;
  Json m_weatherType;
  int m_targetIndex{};
  std::map<int, Json> m_locations;
  std::map<int, Json> m_conditions;
  std::map<std::tuple<EventCode, int, size_t, int>, Json> m_operands;
};
} // namespace editor

#endif
