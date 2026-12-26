#ifndef ORE_EVENT_EXTENSIONS_HPP
#define ORE_EVENT_EXTENSIONS_HPP

#include <functional>
#include <nlohmann/json_fwd.hpp>

namespace editor {
// Read the latest staged document when the user confirms the insertion.
struct EventExtensions {
  std::function<const nlohmann::ordered_json*()> locale;
};
} // namespace editor

#endif
