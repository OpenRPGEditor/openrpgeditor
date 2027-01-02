#include "Database/Templates.hpp"
#include "Database/JsonFormat.hpp"

#include "Database/CommandPreset.hpp"
#include "Database/IModifiable.hpp"
#include "Database/ProjectExtensions.hpp"
#include "Database/Template.hpp"
#include "Database/TemplateCommands.hpp"
#include "Database/TemplateRecords.hpp"
#include "Utils/AtomicFile.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

void to_json(nlohmann::ordered_json& document, const Templates& templ) {
  document = {
      {"templates", templ.templates},
  };
}

void from_json(const nlohmann::ordered_json& document, Templates& templ) {
  if (const auto entries = document.find("templates"); entries != document.end()) {
    entries->get_to(templ.templates);
    templ.m_filteredCache.clear();
  }
}

Templates Templates::load(const std::filesystem::path& path) {
  if (std::ifstream file(path); file.is_open()) {
    nlohmann::ordered_json data = nlohmann::ordered_json::parse(file, nullptr, false);
    if (!data.is_object()) {
      return {};
    }

    const auto entries = data.find("templates");
    if (entries == data.end() || !entries->is_array() || !std::ranges::all_of(*entries, rpgm::validTemplate)) {
      return {};
    }

    Templates ret;
    data.get_to(ret);
    return ret;
  }

  return {};
}

bool Templates::serialize(const std::filesystem::path& path) {
  const nlohmann::ordered_json data = *this;
  if (!rpgm::writeFileAtomic(path, data.dump(rpgm::jsonIndent(path), ' ', false, nlohmann::ordered_json::error_handler_t::replace))) {
    return false;
  }

  markSaved();
  return true;
}

void Templates::forEachChild(const std::function<void(IModifiable&)>& visit) {
  visitChildren(visit, templates);
}

namespace rpgm {
namespace {
void appendPreset(std::vector<CommandPreset>& presets, const Template& record) {
  if (record.type() == Template::TemplateType::Command) {
    presets.push_back({.name = record.name(), .commands = record.commands()});
  }
}
} // namespace

std::vector<CommandPreset> commandPresets(const nlohmann::ordered_json& document) {
  std::vector<CommandPreset> presets;
  const auto entries = document.find("templates");
  if (entries == document.end() || !entries->is_array()) {
    return presets;
  }

  for (const auto& entry : *entries) {
    if (!validTemplate(entry) || !entry.contains("name") || !entry.contains("commands")) {
      continue;
    }

    // Use the same defaults as Templates::load for sparse records.
    appendPreset(presets, entry.get<Template>());
  }

  return presets;
}

std::vector<CommandPreset> commandPresets(const Templates& templates) {
  std::vector<CommandPreset> presets;
  for (const auto& record : templates.templates) {
    appendPreset(presets, record);
  }

  return presets;
}

std::optional<std::string_view> TemplateRecords::eventName(const Json& records, int slot) {
  if (!records.is_array() || slot <= 0 || std::cmp_greater(slot, records.size())) {
    return {};
  }

  const auto& record = records.at(slot - 1);
  const auto type = record.find("type");
  if (type == record.end() || *type != Type::Event) {
    return {};
  }

  const auto name = record.find("name");
  if (name == record.end()) {
    return std::string_view{};
  }

  if (!name->is_string()) {
    return {};
  }

  return name->get_ref<const std::string&>();
}

TemplateRecords::Json TemplateRecords::readEvent(const Json& records, int slot) {
  if (!eventName(records, slot)) {
    return nullptr;
  }

  const auto& record = records.at(slot - 1);
  const auto source = record.find("commands");
  if (source == record.end() || !source->is_string()) {
    return nullptr;
  }

  const TemplateCommands commands(Type::Event, source->get_ref<const std::string&>());
  const auto* event = commands.event();
  return event != nullptr ? *event : Json(nullptr);
}

TemplateRecords::Json TemplateRecords::eventRecord(const Json& records, int slot, std::string_view name, const Json& event) {
  if (slot != 0 && !eventName(records, slot)) {
    return nullptr;
  }

  auto payload = TemplateCommands::encodeEvent(event);
  if (!payload) {
    return nullptr;
  }

  if (slot == 0) {
    return create(records, name, Type::Event, *payload);
  }

  auto updated = records.at(slot - 1);
  updated.update(Json{{"name", name}, {"commands", std::move(*payload)}});
  return updated;
}
} // namespace rpgm
