#ifndef COLOR_FORMATTER_H
#define COLOR_FORMATTER_H

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

enum class EventCode : int;
enum class FormatColor;

#include <string>

struct ColorFormatter {
  struct Run {
    std::string text;
    std::optional<std::uint32_t> rgb;
  };

  static std::vector<Run> runs(std::string_view text);
  static std::string getColorCode(EventCode command, bool color = true);
  static std::string popColor(bool color = true);
  static std::string getColor(FormatColor preset, bool color = true);
};

#endif // COLOR_FORMATTER_H