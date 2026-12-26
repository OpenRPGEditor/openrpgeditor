#ifndef ORE_PROJECT_REFERENCES_HPP
#define ORE_PROJECT_REFERENCES_HPP

#include <functional>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <string_view>

namespace editor {
class ProjectReferences {
public:
  struct Reference {
    std::string pointer;
    std::string directory;
    std::string name;
    std::string extension;
  };

  // Visit asset fields in one database document. Names retain their original
  // case, relative subfolders and any explicit extension.
  static void visit(std::string_view filename, const nlohmann::ordered_json& data, bool mz, bool sideView, const std::function<void(const Reference&)>& callback);
};
} // namespace editor

#endif
