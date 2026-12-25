#ifndef ORE_SCRIPT_PREVIEW_HPP
#define ORE_SCRIPT_PREVIEW_HPP

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace editor {

struct PreviewGameState;

// One synchronous run. Debug views read copies of inspector values, never game objects.
class ScriptPreview final {
public:
  enum class Version : std::uint8_t {
    MV,
    MZ,
  };

  struct Command {
    enum class Kind : std::uint8_t {
      Clear,
      BeginFill,
      EndFill,
      LineStyle,
      DrawRect,
      DrawRoundedRect,
      DrawCircle,
      DrawEllipse,
      MoveTo,
      LineTo,
      ClosePath,
      Text,
    };

    Kind kind{};
    float x{};
    float y{};
    // LineStyle uses width for the stroke. DrawEllipse uses the two radii.
    float width{};
    float height{};
    float radius{};
    std::uint32_t color{}; // 0xRRGGBB
    float alpha{1};
    std::string text;
  };

  struct Inspection {
    std::string group;
    std::string name;
    std::string value;
  };

  struct Result {
    std::vector<Command> commands;
    std::vector<std::string> messages;
    std::string error;
    std::vector<Inspection> inspections;
    int line{};
    int column{};
    bool stopped{};
  };

  static constexpr std::size_t MAX_SOURCE_BYTES = 65536;
  static constexpr std::size_t MAX_COMMANDS = 2048;
  static constexpr std::size_t MAX_MESSAGES = 64;
  static constexpr std::size_t MAX_INSPECTIONS = 128;
  static constexpr std::size_t MAX_MESSAGE_BYTES = 1024;
  static constexpr std::size_t MAX_TEXT_BYTES = 65536;
  static constexpr int MAX_DIMENSION = 16384;

  [[nodiscard]] static Result run(std::string_view script, Version version, int width, int height);
  [[nodiscard]] static Result debug(std::string_view script, Version version, int width, int height);
  static void observe(std::weak_ptr<const PreviewGameState> game);

private:
  [[nodiscard]] static Result evaluate(std::string_view script, Version version, int width, int height, bool debugging);
};
} // namespace editor

#endif
