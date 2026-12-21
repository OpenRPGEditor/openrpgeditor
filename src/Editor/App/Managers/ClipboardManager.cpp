#include "Editor/App/Managers/ClipboardManager.hpp"
#include "glacier/core/ClipboardManager.hpp"

#include <array>
#include <string>

namespace {
using Types = glacier::ClipboardManager::Types;

struct Formats {
  explicit Formats(const std::string& name)
  : mv{"application/rpgmv-" + name, "application/rpgmz-" + name}
  , mz{mv[1], mv[0]} {}

  Types mv;
  Types mz;
};

const Types& mimeTypes(ClipboardManager::Kind kind, bool mz) {
  // Both programs inspect only the first MIME type. The case of each suffix
  // is part of their clipboard format.
  static const std::array formats{Formats("EventCommand"), Formats("MovementCommand"), Formats("EventPage"), Formats("event"), Formats("map"), Formats("actors")};
  const auto index = static_cast<size_t>(kind);
  static const Types empty;
  if (index >= formats.size()) {
    return empty;
  }

  return mz ? formats[index].mz : formats[index].mv;
}
} // namespace

ClipboardManager& ClipboardManager::instance() {
  static ClipboardManager instance;
  return instance;
}

bool ClipboardManager::set(Kind kind, const nlohmann::ordered_json& data) {
  return glacier::ClipboardManager::instance().setJson(mimeTypes(kind, m_mz), data);
}

std::optional<nlohmann::ordered_json> ClipboardManager::get(Kind kind) const {
  return glacier::ClipboardManager::instance().getJson(mimeTypes(kind, m_mz));
}

bool ClipboardManager::has(Kind kind) const {
  return glacier::ClipboardManager::instance().has(mimeTypes(kind, m_mz));
}

void ClipboardManager::setText(std::string_view text) {
  glacier::ClipboardManager::instance().setText(text);
}
