#include "Database/Doc.hpp"
#include "Database/JsonFormat.hpp"
#include "Database/ProjectExtensions.hpp"
#include "Utils/AtomicFile.hpp"
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>
#include <vector>

[[nodiscard]] std::vector<std::string> Doc::texts() const {
  return m_texts;
}

void Doc::setTexts(const std::vector<std::string> texts) {
  if (m_texts == texts) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(texts);
  m_texts = texts;
  if (!signalsDisabled()) {
    emit_signal(textsModified(), this, texts);
  }

  setModified();
}

[[nodiscard]] const std::vector<std::string>& Doc::names() const {
  return m_names;
}

void Doc::setNames(const std::vector<std::string>& names) {
  if (m_names == names) {
    return;
  }

  MODIFIABLE_SET_OLD_VALUE(names);
  m_names = names;
  if (!signalsDisabled()) {
    emit_signal(namesModified(), this, names);
  }

  setModified();
}

void Doc::acceptValues() {
  MODIFIABLE_ACCEPT_VALUE(names);
  MODIFIABLE_ACCEPT_VALUE(texts);
}

void Doc::restoreValues() {
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(names);
  MODIFIABLE_RESTORE_ORIGINAL_VALUE(texts);
}

rpgmutils::signal<void(Doc*, std::vector<std::string>)>& Doc::textsModified() {
  if (!m_textsModified) {
    m_textsModified.emplace();
  }

  return *m_textsModified;
}

rpgmutils::signal<void(Doc*, const std::vector<std::string>&)>& Doc::namesModified() {
  if (!m_namesModified) {
    m_namesModified.emplace();
  }

  return *m_namesModified;
}

void to_json(nlohmann::ordered_json& j, const Doc& doc) {
  j = {
      {"texts", doc.m_texts},
      {"names", doc.m_names},
  };
}

void from_json(const nlohmann::ordered_json& j, Doc& doc) {
  doc.m_texts = j.value("texts", doc.m_texts);
  doc.m_names = j.value("names", doc.m_names);
}

Doc Doc::load(std::string_view path) {
  if (path.empty() || path.contains('\0')) {
    return {};
  }

  std::ifstream file{std::filesystem::path(path)};
  if (!file) {
    return {};
  }

  const auto data = nlohmann::ordered_json::parse(file, nullptr, false);
  if (!rpgm::validTopic(data)) {
    return {};
  }

  return data.get<Doc>();
}

bool Doc::serialize(const std::string_view path) {
  if (path.empty() || path.contains('\0') || m_names.size() != m_texts.size()) {
    return false;
  }

  const nlohmann::ordered_json data = *this;
  return rpgm::writeFileAtomic(std::filesystem::path(path), data.dump(rpgm::jsonIndent(path), ' ', false, nlohmann::ordered_json::error_handler_t::replace));
}
