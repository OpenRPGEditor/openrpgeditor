#include "Database/ColorFormatter.hpp"
#include "Database/EventCode.hpp"

int main() {
  const auto outer = ColorFormatter::getColorCode(EventCode::Comment);
  const auto inner = ColorFormatter::getColor(FormatColor::Red);
  const auto pop = ColorFormatter::popColor();
  const auto runs = ColorFormatter::runs(outer + "A" + inner + "B" + pop + "C" + pop + "D");
  if (runs.size() != 4 || runs[0].rgb != 0x008000 || runs[1].rgb != 0xcb6a6a || runs[2].rgb != runs[0].rgb || runs[3].rgb) {
    return 1;
  }

  const auto literal = ColorFormatter::runs("&pop-color;&push-color=#gggggg;");
  if (literal.size() != 1 || literal[0].text != "&pop-color;&push-color=#gggggg;") {
    return 2;
  }

  return 0;
}
