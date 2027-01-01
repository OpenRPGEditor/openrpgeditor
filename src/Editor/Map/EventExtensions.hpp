#pragma once

#include <functional>
#include <map>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>

namespace editor {
// Read the latest staged document when the user confirms the insertion.
struct EventExtensions {
  struct TemplateTarget {
    using Save = std::function<std::string(int, std::string_view, const nlohmann::ordered_json&)>;
    std::map<int, std::string> names;
    Save save;
    std::function<nlohmann::ordered_json(int)> load;
    std::string error;
  };

  std::function<const nlohmann::ordered_json*()> locale;
  std::function<TemplateTarget()> templates;
};
} // namespace editor
