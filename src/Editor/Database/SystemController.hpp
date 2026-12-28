#ifndef ORE_SYSTEM_CONTROLLER_HPP
#define ORE_SYSTEM_CONTROLLER_HPP

#include "Database/AttackMotions.hpp"
#include "Database/Database.hpp"
#include "Database/DatabaseField.hpp"
#include "Database/EventCommands/ChangeWindowColor.hpp"
#include "Database/Globals.hpp"
#include "Database/SystemFields.hpp"
#include "Database/SystemImages.hpp"
#include "Database/SystemPositions.hpp"
#include "Database/WindowTone.hpp"
#include "Editor/App/TranslationKey.hpp"
#include "Editor/Database/DatabaseCategory.hpp"
#include "Editor/Database/DatabasePages.hpp"
#include "Editor/Database/StartMaps.hpp"
#include "Editor/Project/AudioCategory.hpp"
#include "Editor/Project/ResourceManager.hpp"
#include "glacier/core/Translation.hpp"
#include "glacier/util/Math.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <limits>
#include <magic_enum/magic_enum.hpp>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace editor {
class SystemController {
  using Json = DatabasePages::Json;
  using Path = Json::json_pointer;

public:
  static constexpr int SYSTEM = categoryId(DatabaseCategory::System);
  static constexpr int TYPES = categoryId(DatabaseCategory::Types);
  static constexpr int TERMS = categoryId(DatabaseCategory::Terms);

  enum class Result : std::uint8_t {
    Applied,
    InvalidNumber,
    Rejected,
  };

  using Start = rpgm::SystemPositions::Start;
  using VehicleImage = rpgm::SystemPositions::Image;
  static constexpr auto VEHICLES = rpgm::SystemPositions::VEHICLES;

  using Images = rpgm::SystemImages::Names;

  using ActorNames = std::function<DatabasePages::Names()>;

  explicit SystemController(DatabasePages& pages, ActorNames actors = {})
  : m_pages(&pages)
  , m_actors(std::move(actors)) {}

  [[nodiscard]] int category() const {
    return m_pages->category();
  }

  void refresh() {
    m_category = category();
    m_watch = m_pages->watchSystem();
    m_mz = m_category == SYSTEM && detectMZ();
    // Older blank projects omitted the entire Terms object. Never fill holes in an authored one.
    m_defaults = nullptr;
    if (m_category == TERMS && document().is_object() && !document().contains("terms")) {
      m_defaults = Json{{"terms", rpgm::defaultTerms(detectMZ())}};
    }

    cancelPicker();
  }

  [[nodiscard]] const Json& document() const {
    return m_pages->document();
  }

  [[nodiscard]] const Json* find(const Path& path) const {
    const auto key = path.to_string();
    return rpgm::databaseField(fieldSource(key), key);
  }

  bool set(std::string_view path, Json value) {
    if (!current() || !m_pages->set(path, std::move(value))) {
      return false;
    }

    refresh();
    return true;
  }

  enum class ResizeResult : std::uint8_t {
    Rejected,
    Confirm,
    Applied,
  };

  using TypeList = rpgm::SystemTypeList;

  [[nodiscard]] TypeList types(std::string_view key) const {
    return {document(), key};
  }

  [[nodiscard]] const std::string* typeName(const Path& path) const {
    const auto parent = path.parent_pointer();
    if (category() != TYPES || parent.empty() || !parent.parent_pointer().empty()) {
      return nullptr;
    }

    const auto list = types(parent.back());
    const auto id = rpgm::fieldIndex(path.back(), list.maximum() + 1);
    return id ? list.name(*id) : nullptr;
  }

  [[nodiscard]] bool setTypeName(const Path& path, std::string_view text) {
    const auto* previous = typeName(path);
    return current() && previous != nullptr && (*previous == text || set(path.to_string(), std::string(text)));
  }

  [[nodiscard]] ResizeResult resizeType(const std::string& key, int maximum, bool confirmed) {
    const auto list = types(key);
    if (!current() || m_category != TYPES || !list.available() || maximum < list.minimum()) {
      return ResizeResult::Rejected;
    }

    if (!confirmed && list.removesData(static_cast<std::size_t>(maximum))) {
      return ResizeResult::Confirm;
    }

    auto next = list.resized(maximum);
    return next && set("/" + key, std::move(*next)) ? ResizeResult::Applied : ResizeResult::Rejected;
  }

  struct MessageTerm {
    std::string_view key;
    const char* title;
  };

  // Display related engine terms together without reordering the project's message object.
  static constexpr std::array MESSAGE_TERMS{
      MessageTerm{.key = "alwaysDash", .title = trNoop("Always Dash")},
      MessageTerm{.key = "commandRemember", .title = trNoop("Command Remember")},
      MessageTerm{.key = "touchUI", .title = trNoop("Touch UI")},
      MessageTerm{.key = "bgmVolume", .title = trNoop("BGM Volume")},
      MessageTerm{.key = "bgsVolume", .title = trNoop("BGS Volume")},
      MessageTerm{.key = "meVolume", .title = trNoop("ME Volume")},
      MessageTerm{.key = "seVolume", .title = trNoop("SE Volume")},
      MessageTerm{.key = "possession", .title = trNoop("Possession")},
      MessageTerm{.key = "expTotal", .title = trNoop("EXP Total")},
      MessageTerm{.key = "expNext", .title = trNoop("EXP Next")},
      MessageTerm{.key = "saveMessage", .title = trNoop("Save Message")},
      MessageTerm{.key = "loadMessage", .title = trNoop("Load Message")},
      MessageTerm{.key = "file", .title = trNoop("File")},
      MessageTerm{.key = "autosave", .title = trNoop("Autosave")},
      MessageTerm{.key = "partyName", .title = trNoop("Party Name")},
      MessageTerm{.key = "emerge", .title = trNoop("Emerge")},
      MessageTerm{.key = "preemptive", .title = trNoop("Preemptive")},
      MessageTerm{.key = "surprise", .title = trNoop("Surprise")},
      MessageTerm{.key = "escapeStart", .title = trNoop("Escape Start")},
      MessageTerm{.key = "escapeFailure", .title = trNoop("Escape Failure")},
      MessageTerm{.key = "victory", .title = trNoop("Victory")},
      MessageTerm{.key = "defeat", .title = trNoop("Defeat")},
      MessageTerm{.key = "obtainExp", .title = trNoop("Obtain EXP")},
      MessageTerm{.key = "obtainGold", .title = trNoop("Obtain Gold")},
      MessageTerm{.key = "obtainItem", .title = trNoop("Obtain Item")},
      MessageTerm{.key = "levelUp", .title = trNoop("Level Up")},
      MessageTerm{.key = "obtainSkill", .title = trNoop("Obtain Skill")},
      MessageTerm{.key = "useItem", .title = trNoop("Use Item")},
      MessageTerm{.key = "criticalToEnemy", .title = trNoop("Critical to Enemy")},
      MessageTerm{.key = "criticalToActor", .title = trNoop("Critical to Actor")},
      MessageTerm{.key = "actorDamage", .title = trNoop("Actor Damage")},
      MessageTerm{.key = "actorRecovery", .title = trNoop("Actor Recovery")},
      MessageTerm{.key = "actorGain", .title = trNoop("Actor Gain")},
      MessageTerm{.key = "actorLoss", .title = trNoop("Actor Loss")},
      MessageTerm{.key = "actorDrain", .title = trNoop("Actor Drain")},
      MessageTerm{.key = "actorNoDamage", .title = trNoop("Actor No Damage")},
      MessageTerm{.key = "actorNoHit", .title = trNoop("Actor No Hit")},
      MessageTerm{.key = "enemyDamage", .title = trNoop("Enemy Damage")},
      MessageTerm{.key = "enemyRecovery", .title = trNoop("Enemy Recovery")},
      MessageTerm{.key = "enemyGain", .title = trNoop("Enemy Gain")},
      MessageTerm{.key = "enemyLoss", .title = trNoop("Enemy Loss")},
      MessageTerm{.key = "enemyDrain", .title = trNoop("Enemy Drain")},
      MessageTerm{.key = "enemyNoDamage", .title = trNoop("Enemy No Damage")},
      MessageTerm{.key = "enemyNoHit", .title = trNoop("Enemy No Hit")},
      MessageTerm{.key = "evasion", .title = trNoop("Evasion")},
      MessageTerm{.key = "magicEvasion", .title = trNoop("Magic Evasion")},
      MessageTerm{.key = "magicReflection", .title = trNoop("Magic Reflection")},
      MessageTerm{.key = "counterAttack", .title = trNoop("Counter Attack")},
      MessageTerm{.key = "substitute", .title = trNoop("Substitute")},
      MessageTerm{.key = "buffAdd", .title = trNoop("Buff Add")},
      MessageTerm{.key = "debuffAdd", .title = trNoop("Debuff Add")},
      MessageTerm{.key = "buffRemove", .title = trNoop("Buff Remove")},
      MessageTerm{.key = "actionFailure", .title = trNoop("Action Failure")},
  };

  [[nodiscard]] std::optional<std::string> fieldText(std::string_view path) const {
    if (category() != (path.starts_with("/terms/") ? TERMS : SYSTEM)) {
      return std::nullopt;
    }

    return rpgm::systemText(fieldSource(path), path);
  }

  [[nodiscard]] bool setFieldText(std::string_view path, std::string_view text) {
    const auto previous = fieldText(path);
    return current() && previous && (*previous == text || writeText(path, text));
  }

  [[nodiscard]] std::optional<bool> flag(std::string_view path) const {
    if (category() != SYSTEM) {
      return std::nullopt;
    }

    const auto option = rpgm::systemOption(document(), path, m_mz);
    return option ? std::optional{option->enabled} : std::nullopt;
  }

  [[nodiscard]] bool setFlag(std::string_view path, bool on) {
    if (!current() || m_category != SYSTEM) {
      return false;
    }

    auto option = rpgm::systemOption(document(), path, m_mz);
    return option && (option->enabled == on || set(option->path, std::move(option->toggled)));
  }

  [[nodiscard]] bool setMessage(const Path& path, std::string_view text) {
    if (!current() || m_category != TERMS || !path.to_string().starts_with("/terms/messages/")) {
      return false;
    }

    const auto* value = find(path);
    return value != nullptr && value->is_string() && writeText(path.to_string(), text);
  }

  struct Setting {
    std::string_view key;
    const char* title;
    Json fallback = nullptr;
  };

  [[nodiscard]] static std::span<const Setting> settings(std::string_view group) {
    static const std::array editorSettings{
        Setting{.key = "messageWidth1", .title = trNoop("Message Width (Normal)"), .fallback = 60},
        Setting{.key = "messageWidth2", .title = trNoop("Message Width (with Face)"), .fallback = 47},
        Setting{.key = "jsonFormatLevel", .title = trNoop("JSON Format Level"), .fallback = 1},
    };

    static const std::array advancedSettings{
        Setting{.key = "gameId", .title = trNoop("Game ID")},
        Setting{.key = "screenWidth", .title = trNoop("Screen Width")},
        Setting{.key = "screenHeight", .title = trNoop("Screen Height")},
        Setting{.key = "uiAreaWidth", .title = trNoop("UI Area Width")},
        Setting{.key = "uiAreaHeight", .title = trNoop("UI Area Height")},
        Setting{.key = "screenScale", .title = trNoop("Screen Scale"), .fallback = 1},
        Setting{.key = "mainFontFilename", .title = trNoop("Main Font Filename")},
        Setting{.key = "numberFontFilename", .title = trNoop("Number Font Filename")},
        Setting{.key = "fallbackFonts", .title = trNoop("Fallback Fonts")},
        Setting{.key = "fontSize", .title = trNoop("Font Size")},
        Setting{.key = "windowOpacity", .title = trNoop("Window Opacity"), .fallback = 192},
        Setting{.key = "picturesUpperLimit", .title = trNoop("Pictures Upper Limit"), .fallback = 100},
    };

    if (group == "editor") {
      return editorSettings;
    }

    if (group == "advanced") {
      return advancedSettings;
    }

    return {};
  }

  [[nodiscard]] const Json* settingValue(const Path& path) const {
    const auto* stored = find(path);
    if (stored != nullptr || !m_mz || path.empty()) {
      return stored;
    }

    const auto group = path.parent_pointer();
    if (group.empty() || !group.parent_pointer().empty()) {
      return nullptr;
    }

    if (const auto* parent = find(group); parent != nullptr && !parent->is_object()) {
      return nullptr;
    }

    // Older MZ projects can omit an entire settings group. Opening it must not dirty System.json.
    for (const auto& setting : settings(group.back())) {
      if (setting.key == path.back() && !setting.fallback.is_null()) {
        return &setting.fallback;
      }
    }

    return nullptr;
  }

  static constexpr std::array AUDIO_KEYS{"volume", "pitch", "pan"};

  struct AudioDraft {
    AudioCategory category;
    Json cue;
  };

  struct MusicCue {
    const char* path;
    const char* title;
    AudioCategory category;
  };

  // Presentation order is independent of the key order in System.json.
  static constexpr std::array MUSIC_CUES{
      MusicCue{.path = "/titleBgm", .title = trNoop("Title"), .category = AudioCategory::Bgm},      MusicCue{.path = "/battleBgm", .title = trNoop("Battle"), .category = AudioCategory::Bgm},
      MusicCue{.path = "/victoryMe", .title = trNoop("Victory"), .category = AudioCategory::Me},    MusicCue{.path = "/defeatMe", .title = trNoop("Defeat"), .category = AudioCategory::Me},
      MusicCue{.path = "/gameoverMe", .title = trNoop("Game Over"), .category = AudioCategory::Me}, MusicCue{.path = "/boat/bgm", .title = trNoop("Boat"), .category = AudioCategory::Bgm},
      MusicCue{.path = "/ship/bgm", .title = trNoop("Ship"), .category = AudioCategory::Bgm},       MusicCue{.path = "/airship/bgm", .title = trNoop("Airship"), .category = AudioCategory::Bgm},
  };

  [[nodiscard]] static std::optional<AudioCategory> musicCategory(const Path& path) {
    const auto key = path.to_string();
    for (const auto& cue : MUSIC_CUES) {
      if (key == cue.path) {
        return cue.category;
      }
    }

    return std::nullopt;
  }

  [[nodiscard]] std::optional<AudioCategory> audioCategory(const Path& selected) const {
    if (!current() || m_category != SYSTEM || selected.empty() || selected.back() != "name") {
      return std::nullopt;
    }

    const auto* value = find(selected);
    if (value == nullptr || !value->is_string()) {
      return std::nullopt;
    }

    const auto cue = selected.parent_pointer();
    if (!cue.empty() && cue.parent_pointer() == Path("/sounds")) {
      return AudioCategory::Se;
    }

    return musicCategory(cue);
  }

  [[nodiscard]] std::optional<AudioDraft> requestAudio(const Path& selected, std::string_view name, const Json& mixer) {
    cancelPicker();
    const auto kind = audioCategory(selected);
    if (!kind || !mixer.is_object()) {
      return std::nullopt;
    }

    auto cue = document().at(selected.parent_pointer());
    cue.update(mixer);
    cue.at("name") = name;
    m_audioTarget = selected;
    return AudioDraft{.category = *kind, .cue = std::move(cue)};
  }

  void cancelAudio() {
    m_audioTarget.reset();
  }

  [[nodiscard]] bool acceptAudio(const Json& cue, const Json& initial) {
    const auto target = std::exchange(m_audioTarget, std::nullopt);
    if (!target || !current() || !cue.contains("name") || !cue.at("name").is_string()) {
      return false;
    }

    // Picker defaults are for playback. Only persist missing controls when explicitly changed.
    Json mixer = Json::object();
    for (const auto* key : AUDIO_KEYS) {
      if (cue.contains(key) && (find(target->parent_pointer() / key) != nullptr || !initial.contains(key) || cue.at(key) != initial.at(key))) {
        mixer.emplace(key, Json(cue.at(key)));
      }
    }

    return apply(*target, cue.at("name").get_ref<const std::string&>(), mixer) == Result::Applied;
  }

  [[nodiscard]] Result apply(const Path& selected, std::string_view text, const Json& audio) {
    if (!current() || m_category != SYSTEM || selected.empty()) {
      return Result::Rejected;
    }

    const auto* old = settingValue(selected);
    if (old == nullptr || isMember(selected)) {
      return Result::Rejected;
    }

    Json value;
    if (old->is_boolean()) {
      value = !old->get<bool>();
    } else if (old->is_string()) {
      value = text;
    } else {
      value = Json::parse(text, nullptr, false);
      const bool scale = selected == Path("/advanced/screenScale");
      if (!value.is_number() || (scale && value <= 0) || (!scale && old->is_number_integer() && !value.is_number_integer())) {
        return Result::InvalidNumber;
      }
    }

    auto target = selected;
    if (find(selected) == nullptr) {
      if (value == *old || audio.is_object()) {
        return Result::Rejected;
      }

      const auto parent = selected.parent_pointer();
      if (find(parent) == nullptr) {
        target = parent;
        value = Json{{selected.back(), value}};
      }
    } else if (audio.is_object()) {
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

  [[nodiscard]] static bool isMember(const Path& path) {
    return !path.empty() && (path.parent_pointer() == Path("/partyMembers") || path.parent_pointer() == Path("/magicSkills"));
  }

  [[nodiscard]] static int memberId(const Json& value) {
    if (!value.is_number_integer() || value < 1 || value > std::numeric_limits<int>::max()) {
      return 0;
    }

    return value.get<int>();
  }

  [[nodiscard]] DatabasePages::Names memberNames(bool party) const {
    if (party) {
      auto names = m_actors ? m_actors() : m_pages->constantNames("actors");
      names.erase(names.begin(), names.upper_bound(0));
      return names;
    }

    DatabasePages::Names names;
    const auto* types = find(Path("/skillTypes"));
    if (types != nullptr && types->is_array()) {
      for (std::size_t index = 1; index < types->size() && std::in_range<int>(index); ++index) {
        const auto& name = types->at(index);
        if (name.is_string()) {
          names.emplace(static_cast<int>(index), name.get<std::string>());
        }
      }
    }

    return names;
  }

  struct Members {
    DatabasePages::Names names;
    std::map<int, std::size_t> assigned;

    [[nodiscard]] bool canAdd() const {
      return assigned.size() < names.size();
    }

    [[nodiscard]] bool canChoose(int id) const {
      const auto count = assigned.find(id);
      return canAdd() || (count != assigned.end() && count->second == 1);
    }
  };

  [[nodiscard]] Members members(bool party, const Json& list) const {
    Members result{.names = memberNames(party), .assigned = {}};
    for (const auto& item : list) {
      const int id = memberId(item);
      if (result.names.contains(id)) {
        ++result.assigned[id];
      }
    }

    return result;
  }

  [[nodiscard]] DatabasePages::Names requestMember(bool party, const Path& selected) {
    cancelPicker();
    const Path path(party ? "/partyMembers" : "/magicSkills");
    const auto* list = find(path);
    if (!current() || m_category != SYSTEM || list == nullptr || !list->is_array()) {
      return {};
    }

    const auto slot = selected.empty() ? std::optional{list->size()} : memberSlot(selected, path, *list);
    if (!slot) {
      return {};
    }

    auto choices = memberNames(party);
    for (std::size_t index = 0; index < list->size(); ++index) {
      if (index != *slot) {
        choices.erase(memberId(list->at(index)));
      }
    }

    if (!choices.empty()) {
      m_member = MemberEdit{.path = path, .slot = *slot};
    }

    return choices;
  }

  [[nodiscard]] bool acceptMember(int id, Path& selected) {
    const auto edit = std::exchange(m_member, std::nullopt);
    if (!edit || !current() || m_category != SYSTEM || id <= 0) {
      return false;
    }

    const auto& path = edit->path;
    const auto* list = find(path);
    if (list == nullptr || !list->is_array() || !memberNames(path == Path("/partyMembers")).contains(id)) {
      return false;
    }

    if (edit->slot < list->size() && memberId(list->at(edit->slot)) == id) {
      return true;
    }

    if (std::ranges::any_of(*list, [id](const Json& item) {
          return memberId(item) == id;
        })) {
      return false;
    }

    auto next = *list;
    if (edit->slot < list->size()) {
      next.at(edit->slot) = id;
    } else if (edit->slot == list->size()) {
      next.push_back(id);
    } else {
      return false;
    }

    if (!set(path.to_string(), std::move(next))) {
      return false;
    }

    selected = path / edit->slot;
    return true;
  }

  [[nodiscard]] bool removeMember(Path& selected) {
    if (!current() || m_category != SYSTEM || !isMember(selected)) {
      return false;
    }

    const auto path = selected.parent_pointer();
    const auto* list = find(path);
    if (list == nullptr || !list->is_array()) {
      return false;
    }

    const auto slot = memberSlot(selected, path, *list);
    if (!slot) {
      return false;
    }

    auto next = *list;
    next.erase(*slot);
    const auto count = next.size();
    if (!set(path.to_string(), std::move(next))) {
      return false;
    }

    selected = count == 0 ? Path{} : path / glacier::util::min(*slot, count - 1);
    return true;
  }

  [[nodiscard]] std::optional<bool> imageGroup(const Path& field) const {
    if (category() != SYSTEM || field.empty() || !field.parent_pointer().empty()) {
      return std::nullopt;
    }

    for (const bool title : {true, false}) {
      if (rpgm::SystemImages(title).contains(field.back()) && hasImages(title)) {
        return title;
      }
    }

    return std::nullopt;
  }

  struct SizeOptions {
    std::string_view key;
    std::span<const int> choices;
  };

  static constexpr std::array TILE_SIZES{48, 32, 24, 16};
  static constexpr std::array ICON_SIZES{32, 24, 16, 12, 8};
  static constexpr std::array FACE_SIZES{144, 96, 48, 40, 32};
  static constexpr std::array SIZES{
      SizeOptions{.key = "tileSize", .choices = TILE_SIZES},
      SizeOptions{.key = "iconSize", .choices = ICON_SIZES},
      SizeOptions{.key = "faceSize", .choices = FACE_SIZES},
  };

  [[nodiscard]] bool isMZ() const {
    return m_mz;
  }

  enum class BattleMode : std::uint8_t {
    TurnBased,
    Active,
    Wait,
  };

  [[nodiscard]] std::optional<BattleMode> battleMode() const {
    const auto* value = find(Path("/battleSystem"));
    if (!m_mz || value == nullptr || !value->is_number_integer() || *value < static_cast<int>(BattleMode::TurnBased) || *value > static_cast<int>(BattleMode::Wait)) {
      return std::nullopt;
    }

    return value->get<BattleMode>();
  }

  bool setBattleMode(BattleMode mode) {
    const auto previous = battleMode();
    return previous && *previous != mode && mode >= BattleMode::TurnBased && mode <= BattleMode::Wait && set("/battleSystem", static_cast<int>(mode));
  }

  [[nodiscard]] std::optional<int> assetSize(std::string_view key) const {
    const auto* group = std::ranges::find(SIZES, key, &SizeOptions::key);
    if (!m_mz || group == SIZES.end()) {
      return std::nullopt;
    }

    const auto value = document().find(key);
    if (value == document().end()) {
      // The engine uses the largest preset when older projects omit this field.
      return group->choices.front();
    }

    if (!value->is_number_integer() || *value <= 0 || *value > std::numeric_limits<int>::max()) {
      return std::nullopt;
    }

    return value->get<int>();
  }

  [[nodiscard]] static bool preset(std::string_view key, int size) {
    const auto* group = std::ranges::find(SIZES, key, &SizeOptions::key);
    return group != SIZES.end() && std::ranges::contains(group->choices, size);
  }

  bool setAssetSize(std::string_view key, int size) {
    const auto previous = assetSize(key);
    return previous && *previous != size && preset(key, size) && set("/" + std::string(key), size);
  }

  using MotionField = rpgm::AttackMotions::Field;

  struct MotionRow {
    std::string weapon;
    std::optional<int> type;
    std::optional<int> image;
  };

  [[nodiscard]] DatabasePages::Names motionChoices(MotionField field) const {
    DatabasePages::Names choices;
    if (field == MotionField::Type) {
      for (const auto value : magic_enum::enum_values<MotionType>()) {
        choices.emplace(magic_enum::enum_integer(value), DecodeEnumName(value));
      }
    } else {
      for (const auto value : magic_enum::enum_values<MotionImage>()) {
        choices.emplace(magic_enum::enum_integer(value), m_mz && value == MotionImage::Cane ? glacier::tr("Staff") : DecodeEnumName(value));
      }
    }

    return choices;
  }

  [[nodiscard]] std::vector<MotionRow> motionRows() const {
    std::vector<MotionRow> result;
    if (category() != SYSTEM) {
      return result;
    }

    const rpgm::AttackMotions motions(document());
    result.reserve(motions.size());
    for (std::size_t index = 0; index < motions.size(); ++index) {
      std::string name(motions.weapon(index));
      if (name.empty()) {
        name = index == 0 ? glacier::tr("Bare Hands") : glacier::trFormat("Type {}", index);
      }

      result.push_back({.weapon = std::move(name), .type = motions.value(index, MotionField::Type), .image = motions.value(index, MotionField::Image)});
    }

    return result;
  }

  [[nodiscard]] std::optional<int> requestMotion(std::size_t index, MotionField field) {
    cancelPicker();
    if (!current() || category() != SYSTEM) {
      return std::nullopt;
    }

    const auto value = rpgm::AttackMotions(document()).value(index, field);
    if (value) {
      m_motion = MotionEdit{.index = index, .field = field, .original = *value};
    }

    return value;
  }

  [[nodiscard]] bool acceptMotion(int id) {
    const auto edit = std::exchange(m_motion, std::nullopt);
    if (!edit || !current()) {
      return false;
    }

    if (edit->original == id) {
      return true;
    }

    auto change = rpgm::AttackMotions(document()).change(edit->index, edit->field, id);
    return change && set(change->path, std::move(change->value));
  }

  [[nodiscard]] std::optional<Start> start(std::size_t slot) const {
    return category() == SYSTEM ? rpgm::SystemPositions(document()).start(slot) : std::nullopt;
  }

  [[nodiscard]] std::optional<Start> requestStart(std::size_t slot) {
    cancelPicker();
    const auto position = current() ? start(slot) : std::nullopt;
    if (position) {
      m_start = slot;
    }

    return position;
  }

  [[nodiscard]] std::string acceptStart(Start target, const StartMaps& maps) {
    const auto before = m_start && current() ? start(*m_start) : std::nullopt;
    if (!before || !maps.dimensions) {
      return glacier::tr("The starting position changed. Reopen the picker.");
    }

    if (before->mapId == target.mapId && (target.mapId == 0 || (before->x == target.x && before->y == target.y))) {
      m_start.reset();
      return {};
    }

    if (target.mapId != 0) {
      const auto size = maps.dimensions(target.mapId);
      if (size.width <= 0 || size.height <= 0) {
        return glacier::tr("That map is unavailable. Choose another map.");
      }

      if (target.x < 0 || target.y < 0 || target.x >= size.width || target.y >= size.height) {
        return glacier::trFormat("Choose X from 0 to {} and Y from 0 to {}.", size.width - 1, size.height - 1);
      }
    }

    auto change = rpgm::SystemPositions(document()).move(*m_start, target);
    return change && set(change->path, std::move(change->value)) ? std::string{} : glacier::tr("Could not update the starting position.");
  }

  using Tone = rpgm::WindowTone;

  [[nodiscard]] static Json toneCommand(const Tone& tone) {
    const ChangeWindowColorCommand command(0, Json::array({tone}));
    Json result;
    command.serialize(result);
    return result;
  }

  [[nodiscard]] static Result readToneCommand(const Json& command, Tone& tone) {
    const Path path("/parameters/0");
    if (!command.contains(path)) {
      return Result::Rejected;
    }

    const auto& channels = command.at(path);
    const auto value = rpgm::readWindowTone(channels);
    if (!value || channels.size() != tone.size()) {
      return Result::InvalidNumber;
    }

    tone = *value;
    return Result::Applied;
  }

  [[nodiscard]] std::optional<Tone> windowTone() const {
    if (category() != SYSTEM || !document().is_object()) {
      return std::nullopt;
    }

    const auto* channels = find(Path("/windowTone"));
    return rpgm::readWindowTone(channels == nullptr ? rpgm::neutralWindowTone() : *channels);
  }

  [[nodiscard]] std::optional<Tone> requestTone() {
    cancelPicker();
    auto tone = current() ? windowTone() : std::nullopt;
    m_editingTone = tone.has_value();
    return tone;
  }

  [[nodiscard]] bool acceptTone(const Tone& tone) {
    if (!std::exchange(m_editingTone, false) || !current()) {
      return false;
    }

    const auto* channels = find(Path("/windowTone"));
    if (channels == nullptr && tone == Tone{}) {
      return true;
    }

    auto next = rpgm::withWindowTone(channels == nullptr ? rpgm::neutralWindowTone() : *channels, tone);
    return next && set("/windowTone", std::move(*next));
  }

  [[nodiscard]] std::optional<VehicleImage> vehicleImage(std::size_t slot) const {
    return category() == SYSTEM ? rpgm::SystemPositions(document()).image(slot) : std::nullopt;
  }

  [[nodiscard]] std::optional<VehicleImage> requestVehicle(std::size_t slot) {
    cancelPicker();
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
    if (!slot || !current() || !ResourceManager::validSheetName(name) || index < 0 || index > rpgm::SystemPositions::MAX_CHARACTER_INDEX) {
      return false;
    }

    const auto before = vehicleImage(*slot);
    const bool single = name.empty() || ResourceManager::characterPrefix(name).contains('$');
    if (before && before->name == name && (single || before->index == index)) {
      return true;
    }

    auto change = rpgm::SystemPositions(document()).setImage(*slot, {.name = name, .index = single ? 0 : index});
    return change && set(change->path, std::move(change->value));
  }

  [[nodiscard]] bool hasImages(bool title) const {
    return category() == SYSTEM && rpgm::SystemImages(title).valid(document());
  }

  [[nodiscard]] std::optional<Images> requestImages(bool title) {
    cancelPicker();
    if (!current() || m_category != SYSTEM) {
      return std::nullopt;
    }

    auto names = rpgm::SystemImages(title).read(document());
    if (names) {
      m_title = title;
    }

    return names;
  }

  [[nodiscard]] bool acceptImages(const std::string& first, const std::string& second) {
    const auto title = std::exchange(m_title, std::nullopt);
    if (!title || !current()) {
      return false;
    }

    const rpgm::SystemImages images(*title);
    const auto names = images.read(document());
    if (!names) {
      return false;
    }

    if (names->first == first && names->second == second) {
      return true;
    }

    auto next = document();
    return images.write(next, {.first = first, .second = second}) && set("", std::move(next));
  }

private:
  [[nodiscard]] const Json& fieldSource(std::string_view path) const {
    if (m_defaults.is_object() && current() && (path == "/terms" || path.starts_with("/terms/"))) {
      return m_defaults;
    }

    return document();
  }

  bool writeText(std::string_view path, std::string_view text) {
    if (!m_defaults.is_object()) {
      return set(path, std::string(text));
    }

    // Both callers validate the string slot before editing. Commit creation and text as one undo step.
    auto draft = m_defaults;
    auto& value = draft.at(Path(std::string(path)));
    if (value == text) {
      return true;
    }

    value = text;
    return set("/terms", std::move(draft.at("terms")));
  }

  [[nodiscard]] static std::optional<std::size_t> memberSlot(const Path& selected, const Path& path, const Json& list) {
    if (selected.empty() || selected.parent_pointer() != path) {
      return std::nullopt;
    }

    std::size_t index{};
    const auto& key = selected.back();
    const auto* end = key.data() + key.size();
    const auto parsed = std::from_chars(key.data(), end, index);
    if (parsed.ec != std::errc{} || parsed.ptr != end || index >= list.size() || std::to_string(index) != key) {
      return std::nullopt;
    }

    return index;
  }

  struct MemberEdit {
    Path path;
    std::size_t slot;
  };

  struct MotionEdit {
    std::size_t index;
    MotionField field;
    int original;
  };

  void cancelPicker() {
    cancelAudio();
    m_title.reset();
    m_vehicle.reset();
    m_editingTone = false;
    m_start.reset();
    m_motion.reset();
    m_member.reset();
  }

  [[nodiscard]] bool detectMZ() const {
    namespace fs = std::filesystem;
    const auto root = m_pages->file().parent_path().parent_path();
    if (const auto* database = ::Database::instance(); database != nullptr && database->basePath == root) {
      return database->isMZ();
    }

    std::error_code error;
    if (fs::is_regular_file(root / "Game.rmmzproject", error)) {
      return true;
    }

    if (fs::is_regular_file(root / "Game.rpgproject", error)) {
      return false;
    }

    return document().contains("advanced") || document().contains("battleSystem");
  }

  [[nodiscard]] bool current() const {
    return category() == m_category && m_watch.valid();
  }

  DatabasePages* m_pages;
  ActorNames m_actors;
  Json m_defaults;
  std::optional<MemberEdit> m_member;
  std::optional<Path> m_audioTarget;
  DatabasePages::RecordWatch m_watch;
  int m_category{-1};
  bool m_mz{};
  std::optional<bool> m_title;
  std::optional<std::size_t> m_vehicle;
  bool m_editingTone{};
  std::optional<std::size_t> m_start;
  std::optional<MotionEdit> m_motion;
};
} // namespace editor

#endif
