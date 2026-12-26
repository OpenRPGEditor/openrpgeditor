#pragma once

#include "Editor/Scripting/Bindings.hpp"
#include "Editor/Scripting/Plugins/PluginFiles.hpp"
#include "glacier/core/Translation.hpp"

#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <span>

namespace ore::script {
// One immutable catalog set per successful load. A command editor can inherit
// that snapshot without sharing subsequent changes with its parent.
class PluginTranslations {
public:
  void bind(Bindings& api) {
    api.method("tr", *this, &PluginTranslations::translate)
        .method("trFormat", *this, &PluginTranslations::formatOne)
        .method("trFormat", *this, &PluginTranslations::formatTwo)
        .method("trFormat", *this, &PluginTranslations::formatThree);
    api.scope("ui").method("tr", *this, &PluginTranslations::translate).method("locale", *this, &PluginTranslations::locale);
  }

  bool load(const std::filesystem::path& directory, const std::string& path, glacier::DiagnosticBag& diagnostics, bool optional = false) {
    std::string data;
    glacier::DiagnosticBag silent([](const auto&) {});
    if (!PluginFiles::read(directory, path, data, optional ? silent : diagnostics, MAX_BYTES)) {
      return false;
    }

    auto manifest = nlohmann::json::parse(data, nullptr, false);
    if (!manifest.is_object() || manifest.size() > 128) {
      diagnostics.warning("{}", glacier::trFormat("Expected a locale map in '{}'", path));
      return false;
    }

    auto next = std::make_shared<Catalogs>();
    size_t remaining = MAX_BYTES - data.size();
    size_t entries = 0;
    for (const auto& [tag, source] : manifest.items()) {
      const auto key = normalize(tag);
      if (key.empty() || next->contains(key)) {
        diagnostics.warning("{}", glacier::trFormat("Invalid or duplicate translation locale '{}'", tag));
        return false;
      }

      auto& catalog = (*next)[key];
      if (source.is_string()) {
        const auto& file = source.get_ref<const std::string&>();
        if (!PluginFiles::read(directory, file, data, diagnostics, remaining)) {
          return false;
        }

        remaining -= data.size();
        const bool valid = file.ends_with(".mo") ? glacier::moloader::mergeBytes(data, catalog) : file.ends_with(".json") && readJson(nlohmann::json::parse(data, nullptr, false), catalog);
        if (!valid) {
          diagnostics.warning("{}", glacier::trFormat("Cannot decode translation catalog '{}'", file));
          return false;
        }
      } else if (!readJson(source, catalog)) {
        diagnostics.warning("{}", glacier::trFormat("Expected string translations for '{}'", tag));
        return false;
      }

      entries += catalog.size();
      if (entries > 65536) {
        diagnostics.warning("{}", glacier::tr("Plugin translation catalog exceeds the entry limit"));
        return false;
      }
    }

    m_catalogs = std::move(next);
    return true;
  }

private:
  using Catalogs = std::map<std::string, glacier::TranslationCatalog>;
  static constexpr size_t MAX_BYTES = 8 * 1024 * 1024;
  std::shared_ptr<const Catalogs> m_catalogs;

  static bool readJson(const nlohmann::json& json, glacier::TranslationCatalog& catalog) {
    if (!json.is_object()) {
      return false;
    }

    for (const auto& [key, value] : json.items()) {
      if (!value.is_string()) {
        return false;
      }

      const auto& translation = value.get_ref<const std::string&>();
      if (!key.empty() && !translation.empty()) {
        catalog.emplace(key, translation);
      }
    }

    return true;
  }

  static std::string normalize(std::string_view tag) {
    std::string key(tag.substr(0, tag.find_first_of(".@")));
    for (char& ch : key) {
      if (ch == '-') {
        ch = '_';
      } else if (ch >= 'A' && ch <= 'Z') {
        ch = char(ch - 'A' + 'a');
      }
    }

    return key;
  }

  std::string locale() const {
    return glacier::translations().locale();
  }

  std::string translate(const std::string& source) const {
    if (m_catalogs) {
      auto key = normalize(glacier::translations().locale());
      while (!key.empty()) {
        const auto catalog = m_catalogs->find(key);
        if (catalog != m_catalogs->end()) {
          const auto text = catalog->second.find(source);
          if (text != catalog->second.end()) {
            return text->second;
          }
        }

        const auto split = key.rfind('_');
        if (split == std::string::npos) {
          break;
        }

        key.resize(split);
      }
    }

    return glacier::tr(source);
  }

  // A translator controls the format string. Only string placeholders and
  // escaped braces are meaningful. Substituted text is always literal.
  static std::optional<std::string> substitute(std::string_view pattern, std::span<const std::string_view> args) {
    constexpr size_t maxOutput = 1024 * 1024;
    std::string result;
    size_t next = 0;
    bool indexed = false;
    for (size_t i = 0; i < pattern.size(); ++i) {
      if (result.size() >= maxOutput) {
        return std::nullopt;
      }

      if (pattern[i] != '{' && pattern[i] != '}') {
        result += pattern[i];
        continue;
      }

      if (i + 1 < pattern.size() && pattern[i + 1] == pattern[i]) {
        result += pattern[i++];
        continue;
      }

      if (pattern[i] != '{') {
        return std::nullopt;
      }

      size_t index;
      if (i + 1 < pattern.size() && pattern[i + 1] == '}' && !indexed) {
        index = next++;
        ++i;
      } else if (i + 2 < pattern.size() && pattern[i + 1] >= '0' && pattern[i + 1] <= '2' && pattern[i + 2] == '}' && !next) {
        indexed = true;
        index = size_t(pattern[i + 1] - '0');
        i += 2;
      } else {
        return std::nullopt;
      }

      if (index >= args.size() || args[index].size() > maxOutput - result.size()) {
        return std::nullopt;
      }

      result += args[index];
    }

    return result;
  }

  std::string format(const std::string& source, std::initializer_list<std::string_view> args) const {
    if (auto result = substitute(translate(source), args)) {
      return std::move(*result);
    }

    if (auto result = substitute(source, args)) {
      return std::move(*result);
    }

    return source;
  }

  std::string formatOne(const std::string& source, const std::string& a) const {
    return format(source, {a});
  }

  std::string formatTwo(const std::string& source, const std::string& a, const std::string& b) const {
    return format(source, {a, b});
  }

  std::string formatThree(const std::string& source, const std::string& a, const std::string& b, const std::string& c) const {
    return format(source, {a, b, c});
  }
};
} // namespace ore::script
