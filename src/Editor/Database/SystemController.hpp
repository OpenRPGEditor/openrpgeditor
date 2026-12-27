#ifndef ORE_SYSTEM_CONTROLLER_HPP
#define ORE_SYSTEM_CONTROLLER_HPP

#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace editor {
class SystemController {
  using Json = DatabasePages::Json;
  using Path = Json::json_pointer;

public:
  static constexpr int SYSTEM = 12;
  static constexpr int TYPES = 13;
  static constexpr int TERMS = 14;

  enum class Result : std::uint8_t {
    Applied,
    InvalidNumber,
    Rejected,
  };

  static constexpr std::array VEHICLES{"boat", "ship", "airship"};

  struct VehicleImage {
    std::string name;
    int index{};
  };

  struct Images {
    std::string first;
    std::string second;
  };

  explicit SystemController(DatabasePages& pages)
  : m_pages(&pages) {}

  [[nodiscard]] int category() const {
    return m_pages->category();
  }

  void refresh() {
    m_category = category();
    m_watch = m_pages->watchSystem();
    m_title.reset();
    m_vehicle.reset();
    m_editingTone = false;
  }

  [[nodiscard]] const Json& document() const {
    return m_pages->document();
  }

  [[nodiscard]] const Json* find(const Path& path) const {
    return document().contains(path) ? &document().at(path) : nullptr;
  }

  bool set(std::string_view path, Json value) {
    if (!current() || !m_pages->set(path, std::move(value))) {
      return false;
    }

    refresh();
    return true;
  }

  [[nodiscard]] bool resizeType(const std::string& key, int maximum) {
    const auto* values = find(Path{} / key);
    if (!current() || m_category != TYPES || values == nullptr || !values->is_array() || maximum < (key == "equipTypes" ? 1 : 0)) {
      return false;
    }

    auto next = *values;
    // Slot zero belongs to the engine. The displayed maximum is the last ID.
    next.get_ref<Json::array_t&>().resize(static_cast<std::size_t>(maximum) + 1, "");
    return set("/" + key, std::move(next));
  }

  [[nodiscard]] Result apply(const Path& selected, std::string_view text, const Json& audio) {
    if (!current() || m_category != SYSTEM || selected.empty()) {
      return Result::Rejected;
    }

    const auto* old = find(selected);
    if (old == nullptr) {
      return Result::Rejected;
    }

    Json value;
    if (old->is_boolean()) {
      value = !old->get<bool>();
    } else if (old->is_string()) {
      value = text;
    } else {
      value = Json::parse(text, nullptr, false);
      if (!value.is_number() || (old->is_number_integer() && !value.is_number_integer())) {
        return Result::InvalidNumber;
      }
    }

    auto target = selected;
    if (audio.is_object()) {
      target = selected.parent_pointer();
      auto cue = document().at(target);
      if (!cue.is_object() || selected.back() != "name" || !value.is_string()) {
        return Result::Rejected;
      }

      cue.at("name") = std::move(value);
      cue.update(audio);
      value = std::move(cue);
    }

    return set(target.to_string(), std::move(value)) ? Result::Applied : Result::Rejected;
  }

  [[nodiscard]] bool resizeList(bool party, bool add, Path& selected) {
    const Path path(party ? "/partyMembers" : "/magicSkills");
    const auto* values = find(path);
    if (!current() || m_category != SYSTEM || values == nullptr || !values->is_array()) {
      return false;
    }

    auto next = *values;
    if (add) {
      next.push_back(1);
    } else {
      if (selected.empty() || selected.parent_pointer() != path) {
        return false;
      }

      std::size_t index{};
      const auto& key = selected.back();
      const auto* end = key.data() + key.size();
      const auto parsed = std::from_chars(key.data(), end, index);
      if (parsed.ec != std::errc{} || parsed.ptr != end || index >= next.size()) {
        return false;
      }

      next.erase(index);
    }

    const auto count = next.size();
    if (!set(path.to_string(), std::move(next))) {
      return false;
    }

    if (add) {
      selected = path / (count - 1);
    }

    return true;
  }

  [[nodiscard]] std::optional<bool> imageGroup(const Path& field) const {
    if (category() != SYSTEM || field.empty() || !field.parent_pointer().empty()) {
      return std::nullopt;
    }

    for (const bool title : {true, false}) {
      if ((field.back() == firstKey(title) || field.back() == secondKey(title)) && hasImages(title)) {
        return title;
      }
    }

    return std::nullopt;
  }

  using Tone = std::array<int, 3>;

  [[nodiscard]] std::optional<Tone> windowTone() const {
    const auto* value = find(Path("/windowTone"));
    Tone tone{};
    if (category() != SYSTEM || value == nullptr || !value->is_array() || value->size() < tone.size()) {
      return std::nullopt;
    }

    for (std::size_t index = 0; index < tone.size(); ++index) {
      const auto& channel = value->at(index);
      if (!channel.is_number_integer() || channel < -255 || channel > 255) {
        return std::nullopt;
      }

      tone.at(index) = channel.get<int>();
    }

    return tone;
  }

  [[nodiscard]] std::optional<Tone> requestTone() {
    m_vehicle.reset();
    m_title.reset();
    auto tone = current() ? windowTone() : std::nullopt;
    m_editingTone = tone.has_value();
    return tone;
  }

  [[nodiscard]] bool acceptTone(const Tone& tone) {
    if (!std::exchange(m_editingTone, false) || !current()) {
      return false;
    }

    auto next = document().at("windowTone");
    for (std::size_t index = 0; index < tone.size(); ++index) {
      const int channel = tone.at(index);
      if (channel < -255 || channel > 255) {
        return false;
      }

      next.at(index) = channel;
    }

    return set("/windowTone", std::move(next));
  }

  [[nodiscard]] std::optional<VehicleImage> vehicleImage(std::size_t slot) const {
    if (category() != SYSTEM || slot >= VEHICLES.size()) {
      return std::nullopt;
    }

    const auto* vehicle = find(Path{} / VEHICLES.at(slot));
    if (vehicle == nullptr || !vehicle->contains("characterName") || !vehicle->contains("characterIndex")) {
      return std::nullopt;
    }

    const auto& name = vehicle->at("characterName");
    const auto& index = vehicle->at("characterIndex");
    if (!name.is_string() || !index.is_number_integer() || index < 0 || index > 7) {
      return std::nullopt;
    }

    return VehicleImage{.name = name.get<std::string>(), .index = index.get<int>()};
  }

  [[nodiscard]] std::optional<VehicleImage> requestVehicle(std::size_t slot) {
    m_vehicle.reset();
    m_editingTone = false;
    m_title.reset();
    if (!current()) {
      return std::nullopt;
    }

    auto image = vehicleImage(slot);
    if (image) {
      m_vehicle = slot;
    }

    return image;
  }

  [[nodiscard]] bool acceptVehicle(const std::string& name, int index) {
    const auto slot = std::exchange(m_vehicle, std::nullopt);
    if (!slot || !current() || !ResourceManager::validSheetName(name) || index < 0 || index > 7) {
      return false;
    }

    const auto path = Path{} / VEHICLES.at(*slot);
    auto next = document().at(path);
    next.at("characterName") = name;
    next.at("characterIndex") = name.empty() || ResourceManager::characterPrefix(name).contains('$') ? 0 : index;
    return set(path.to_string(), std::move(next));
  }

  [[nodiscard]] bool hasImages(bool title) const {
    const auto& data = document();
    const auto valid = [&data](const char* key) {
      return data.contains(key) && data.at(key).is_string();
    };

    return valid(firstKey(title)) && valid(secondKey(title));
  }

  [[nodiscard]] std::optional<Images> requestImages(bool title) {
    m_title.reset();
    m_vehicle.reset();
    m_editingTone = false;
    if (!current() || m_category != SYSTEM || !hasImages(title)) {
      return std::nullopt;
    }

    m_title = title;
    return Images{.first = document().at(firstKey(title)).get<std::string>(), .second = document().at(secondKey(title)).get<std::string>()};
  }

  [[nodiscard]] bool acceptImages(const std::string& first, const std::string& second) {
    const auto title = std::exchange(m_title, std::nullopt);
    if (!title || !current()) {
      return false;
    }

    auto next = document();
    next.at(firstKey(*title)) = first;
    next.at(secondKey(*title)) = second;
    return set("", std::move(next));
  }

private:
  [[nodiscard]] bool current() const {
    return category() == m_category && m_watch.valid();
  }

  static const char* firstKey(bool title) {
    return title ? "title1Name" : "battleback1Name";
  }

  static const char* secondKey(bool title) {
    return title ? "title2Name" : "battleback2Name";
  }

  DatabasePages* m_pages;
  DatabasePages::RecordWatch m_watch;
  int m_category{-1};
  std::optional<bool> m_title;
  std::optional<std::size_t> m_vehicle;
  bool m_editingTone{};
};
} // namespace editor

#endif
