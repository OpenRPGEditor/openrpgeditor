#pragma once

namespace editor {
struct RoutePoint {
  int x{};
  int y{};

  bool operator==(const RoutePoint&) const = default;
};
} // namespace editor
