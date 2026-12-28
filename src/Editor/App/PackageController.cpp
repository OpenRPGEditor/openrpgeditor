#include "Editor/App/PackageController.hpp"
#include "glacier/core/Translation.hpp"

#include <charconv>
#include <cstddef>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace editor {
namespace {
using Json = nlohmann::ordered_json;
using Field = PackageController::Field;

bool windowKey(const Field& field) {
  return field.page == 1 || std::string_view(field.key) == "title" || std::string_view(field.key) == "icon";
}

std::string display(const Json& draft, const Field& field) {
  if (windowKey(field) && (!draft.contains("window") || !draft.at("window").is_object())) {
    return field.fallback;
  }

  const auto& object = windowKey(field) ? draft.at("window") : draft;
  const auto it = object.find(field.key);
  if (it == object.end()) {
    return field.fallback;
  }

  return it->is_string() ? it->get<std::string>() : it->dump();
}
} // namespace

bool PackageController::open(const std::filesystem::path& project) {
  if (!m_model.open(project / "package.json") || !m_model.exists()) {
    m_error = m_model.error();
    return false;
  }

  m_draft = m_model.document();
  m_needsRepair = !m_model.validate(m_draft);
  m_error = m_model.error();
  m_savedJson = json();
  refresh();
  m_saved = m_values;
  return true;
}

std::string PackageController::json() const {
  return m_draft.dump(2);
}

void PackageController::refresh() {
  for (std::size_t index = 0; index < FIELDS.size(); ++index) {
    m_values.at(index) = display(m_draft, FIELDS.at(index));
  }

  if (m_draft == m_model.document()) {
    m_extraChanges = false;
    return;
  }

  // A raw edit can change an unknown property or explicitly add a default
  // without changing the value shown by any structured field.
  auto original = m_model.document();
  auto draft = m_draft;
  for (const auto& field : FIELDS) {
    if (display(original, field) == display(draft, field)) {
      continue;
    }

    for (auto* document : {&original, &draft}) {
      if (!windowKey(field)) {
        document->erase(field.key);
      } else if (const auto window = document->find("window"); window != document->end() && window->is_object()) {
        window->erase(field.key);
      }
    }
  }

  m_extraChanges = original != draft;
}

bool PackageController::modified(std::string_view text) const {
  return text != m_savedJson;
}

bool PackageController::modified(const Values& values) const {
  return m_extraChanges || values != m_saved;
}

bool PackageController::editJson(std::string_view text) {
  auto next = Json::parse(text.begin(), text.end(), nullptr, false);
  if (next.is_discarded() || !next.is_object()) {
    m_error = glacier::tr("Enter a valid JSON object.");
    return false;
  }

  if (!m_model.validate(next)) {
    m_error = glacier::tr(m_model.error());
    return false;
  }

  m_needsRepair = false;
  m_error.clear();
  m_draft = std::move(next);
  refresh();
  return true;
}

bool PackageController::editFields(const Values& values) {
  if (m_needsRepair) {
    return false;
  }

  auto next = m_draft;
  for (std::size_t index = 0; index < FIELDS.size(); ++index) {
    const auto& field = FIELDS.at(index);
    const auto& value = values.at(index);
    if (value == m_values.at(index)) {
      continue;
    }

    if (windowKey(field) && !next.contains("window")) {
      next.emplace("window", Json::object());
    }

    auto& target = windowKey(field) ? next.at("window") : next;
    if (value.empty() && std::string_view(field.key) != "name" && std::string_view(field.key) != "main") {
      target.erase(field.key);
      continue;
    }

    const auto entry = target.emplace(field.key, nullptr).first;
    if (field.kind == Kind::Number) {
      int number{};
      const auto parsed = std::from_chars(value.data(), value.data() + value.size(), number);
      if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() || number <= 0) {
        m_error = glacier::trFormat("{} must be a positive integer.", field.key);
        return false;
      }

      *entry = number;
    } else if (field.kind == Kind::Toggle) {
      *entry = value == "true";
    } else {
      *entry = value;
    }
  }

  m_error.clear();
  m_draft = std::move(next);
  refresh();
  return true;
}

bool PackageController::save() {
  if (!m_model.save(m_draft)) {
    m_error = glacier::tr(m_model.error());
    return false;
  }

  m_savedJson = json();
  m_saved = m_values;
  m_extraChanges = false;
  m_error.clear();
  return true;
}
} // namespace editor
