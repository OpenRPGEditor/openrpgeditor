#include "Editor/Project/ProjectReferences.hpp"

#include "Database/DatabaseFiles.hpp"
#include "Database/EventCode.hpp"
#include <cstddef>
#include <format>
#include <limits>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>

namespace editor {
namespace {
using Json = nlohmann::ordered_json;
using Callback = std::function<void(const ProjectReferences::Reference&)>;

// Only known schema keys and array indices contribute to the pointer.
// Strings supplied by a project are values, never path segments.
struct Node {
  const Json* value{};
  std::string pointer;

  [[nodiscard]] Node field(std::string_view key) const {
    if (!value || !value->is_object()) {
      return {};
    }

    const auto child = value->find(key);
    if (child == value->end()) {
      return {};
    }

    return {&*child, std::format("{}/{}", pointer, key)};
  }

  [[nodiscard]] Node at(std::size_t index) const {
    if (!value || !value->is_array() || index >= value->size()) {
      return {};
    }

    return {&value->at(index), std::format("{}/{}", pointer, index)};
  }

  void each(const auto& visit) const {
    if (!value || !value->is_array()) {
      return;
    }

    for (std::size_t i = 0; i < value->size(); ++i) {
      if (!value->at(i).is_null()) {
        visit(at(i));
      }
    }
  }

  [[nodiscard]] EventCode code() const {
    if (value && value->is_object()) {
      const auto id = value->find("code");
      if (id != value->end() && id->is_number_integer() && *id > 0 && *id <= std::numeric_limits<int>::max()) {
        return static_cast<EventCode>(id->get<int>());
      }
    }

    return EventCode::Event_Dummy;
  }
};

class Visitor {
public:
  explicit Visitor(const Callback& callback)
  : m_callback(callback) {}

  void asset(const Node& field, std::string_view directory, std::string_view extension = ".png") const {
    if (!field.value || !field.value->is_string()) {
      return;
    }

    const auto& name = field.value->get_ref<const std::string&>();
    if (!name.empty()) {
      m_callback({field.pointer, std::string(directory), name, std::string(extension)});
    }
  }

  void audio(const Node& sound, std::string_view directory) const {
    asset(sound.field("name"), directory, ".ogg");
  }

  void battlebacks(const Node& record) const {
    asset(record.field("battleback1Name"), "img/battlebacks1");
    asset(record.field("battleback2Name"), "img/battlebacks2");
  }

  void system(const Node& data, bool mz, std::string_view enemyDirectory) const {
    battlebacks(data);
    asset(data.field("battlerName"), enemyDirectory);
    asset(data.field("title1Name"), "img/titles1");
    asset(data.field("title2Name"), "img/titles2");
    audio(data.field("titleBgm"), "audio/bgm");
    audio(data.field("battleBgm"), "audio/bgm");
    for (const auto* field : {"victoryMe", "defeatMe", "gameoverMe"}) {
      audio(data.field(field), "audio/me");
    }

    data.field("sounds").each([&](const Node& sound) {
      audio(sound, "audio/se");
    });
    for (const auto* field : {"boat", "ship", "airship"}) {
      const auto vehicle = data.field(field);
      asset(vehicle.field("characterName"), "img/characters");
      audio(vehicle.field("bgm"), "audio/bgm");
    }

    if (mz) {
      const auto advanced = data.field("advanced");
      asset(advanced.field("mainFontFilename"), "fonts", "");
      asset(advanced.field("numberFontFilename"), "fonts", "");
    }
  }

  void animation(const Node& entry, bool mz) const {
    const auto frames = entry.field("frames");
    const bool legacy = !mz || (frames.value && frames.value->is_array());
    if (legacy) {
      asset(entry.field("animation1Name"), "img/animations");
      asset(entry.field("animation2Name"), "img/animations");
    } else {
      asset(entry.field("effectName"), "effects", ".efkefc");
    }

    entry.field(legacy ? "timings" : "soundTimings").each([&](const Node& timing) {
      audio(timing.field("se"), "audio/se");
    });
  }

  void map(const Node& data) const {
    battlebacks(data);
    asset(data.field("parallaxName"), "img/parallaxes");
    audio(data.field("bgm"), "audio/bgm");
    audio(data.field("bgs"), "audio/bgs");
    data.field("events").each([&](const Node& event) {
      event.field("pages").each([&](const Node& page) {
        asset(page.field("image").field("characterName"), "img/characters");
        route(page.field("moveRoute"));
        commands(page);
      });
    });
  }

  void commands(const Node& page) const {
    page.field("list").each([&](const Node& event) {
      const auto params = event.field("parameters");
      switch (event.code()) {
      case EventCode::Show_Text:
        asset(params.at(0), "img/faces");
        break;
      case EventCode::Change_Battle_BGM:
      case EventCode::Play_BGM:
        audio(params.at(0), "audio/bgm");
        break;
      case EventCode::Change_Victory_ME:
      case EventCode::Change_Defeat_ME:
      case EventCode::Play_ME:
        audio(params.at(0), "audio/me");
        break;
      case EventCode::Change_Vehicle_BGM:
        audio(params.at(1), "audio/bgm");
        break;
      case EventCode::Set_Movement_Route:
        route(params.at(1));
        break;
      case EventCode::Movement_Route_Step:
        // The editor repeats each route step in a continuation. Both
        // persisted fields must be fixed when an asset is renamed.
        step(params.at(0));
        break;
      case EventCode::Show_Picture:
        asset(params.at(1), "img/pictures");
        break;
      case EventCode::Play_BGS:
        audio(params.at(0), "audio/bgs");
        break;
      case EventCode::Play_SE:
        audio(params.at(0), "audio/se");
        break;
      case EventCode::Play_Movie:
        asset(params.at(0), "movies", ".webm");
        break;
      case EventCode::Change_Battle_Back:
        asset(params.at(0), "img/battlebacks1");
        asset(params.at(1), "img/battlebacks2");
        break;
      case EventCode::Change_Parallax:
        asset(params.at(0), "img/parallaxes");
        break;
      case EventCode::Change_Actor_Images:
        asset(params.at(1), "img/characters");
        asset(params.at(3), "img/faces");
        asset(params.at(5), "img/sv_actors");
        break;
      case EventCode::Change_Vehicle_Image:
        asset(params.at(1), "img/characters");
        break;
      default:
        break;
      }
    });
  }

private:
  void route(const Node& movement) const {
    movement.field("list").each([&](const Node& command) {
      step(command);
    });
  }

  void step(const Node& command) const {
    switch (command.code()) {
    case EventCode::Change_Image:
      asset(command.field("parameters").at(0), "img/characters");
      break;
    case EventCode::Play_SE_del_Movement:
      audio(command.field("parameters").at(0), "audio/se");
      break;
    default:
      break;
    }
  }

  const Callback& m_callback;
};

bool mapFile(std::string_view name) {
  if (!name.starts_with("Map") || !name.ends_with(".json")) {
    return false;
  }

  name.remove_prefix(3);
  name.remove_suffix(5);
  return name.size() >= 3 && name.find_first_not_of("0123456789") == name.npos && name.find_first_not_of('0') != name.npos;
}
} // namespace

void ProjectReferences::visit(std::string_view filename, const nlohmann::ordered_json& data, bool mz, bool sideView, const std::function<void(const Reference&)>& callback) {
  if (!callback) {
    return;
  }

  namespace files = rpgm::files;
  const Visitor visitor(callback);
  const Node root{&data, {}};
  const auto* enemyDirectory = sideView ? "img/sv_enemies" : "img/enemies";
  if (filename == files::SYSTEM) {
    visitor.system(root, mz, enemyDirectory);
  } else if (mapFile(filename)) {
    visitor.map(root);
  } else if (filename == files::ACTORS) {
    root.each([&](const Node& actor) {
      visitor.asset(actor.field("characterName"), "img/characters");
      visitor.asset(actor.field("faceName"), "img/faces");
      visitor.asset(actor.field("battlerName"), "img/sv_actors");
    });
  } else if (filename == files::ENEMIES) {
    root.each([&](const Node& enemy) {
      visitor.asset(enemy.field("battlerName"), enemyDirectory);
    });
  } else if (filename == files::TILESETS) {
    root.each([&](const Node& set) {
      set.field("tilesetNames").each([&](const Node& sheet) {
        visitor.asset(sheet, "img/tilesets");
      });
    });
  } else if (filename == files::ANIMATIONS) {
    root.each([&](const Node& entry) {
      visitor.animation(entry, mz);
    });
  } else if (filename == files::COMMON_EVENTS) {
    root.each([&](const Node& event) {
      visitor.commands(event);
    });
  } else if (filename == files::TROOPS) {
    root.each([&](const Node& troop) {
      troop.field("pages").each([&](const Node& page) {
        visitor.commands(page);
      });
    });
  }
}
} // namespace editor
