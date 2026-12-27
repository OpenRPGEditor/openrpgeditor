#ifndef ORE_START_MAPS_HPP
#define ORE_START_MAPS_HPP

#include <functional>
#include <map>
#include <string>

namespace editor {
struct StartMaps {
  struct Size {
    int width{};
    int height{};
  };

  std::function<std::map<int, std::string>()> names;
  std::function<Size(int)> dimensions;
};
} // namespace editor

#endif
