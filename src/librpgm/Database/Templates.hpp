#pragma once

#include "Database/IModifiable.hpp"
#include "Database/Template.hpp"
#include <filesystem>
#include <functional>
#include <nlohmann/json_fwd.hpp>
#include <unordered_map>
#include <vector>

class Templates final : public IModifiable {
  mutable std::unordered_map<Template::TemplateType, std::vector<Template>> m_filteredCache;

public:
  friend void to_json(nlohmann::ordered_json& document, const Templates& templ);
  friend void from_json(const nlohmann::ordered_json& document, Templates& templ);
  std::vector<Template> templates;

  static Templates load(const std::filesystem::path& path);
  bool serialize(const std::filesystem::path& path);

  void addTemplate(const Template& tmpl) {
    templates.push_back(tmpl);
    m_filteredCache.clear();
  }

  std::vector<Template>& templateList(Template::TemplateType type) {
    auto [entry, inserted] = m_filteredCache.try_emplace(type);
    if (inserted) {
      for (const auto& record : templates) {
        if (record.type() == type) {
          entry->second.push_back(record);
        }
      }
    }

    return entry->second;
  }

protected:
  void forEachChild(const std::function<void(IModifiable&)>& visit) override;
};

void to_json(nlohmann::ordered_json& document, const Templates& templ);
void from_json(const nlohmann::ordered_json& document, Templates& templ);
