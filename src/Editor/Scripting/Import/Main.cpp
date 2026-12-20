#include "Converter.hpp"
#include <fstream>
#include <iostream>

int main(int argc, char** argv) {
  if (argc < 3 || argc > 5) {
    std::cerr << "Usage: ore_convert input script.as [encoding] [2000|2003]\n";
    return 2;
  }

  std::ifstream script(argv[2]);
  if (!script) {
    return 2;
  }

  std::string source(std::istreambuf_iterator<char>(script), {});
  const auto result = ore::script::convert(argv[1], source, argc >= 4 ? argv[3] : "", argc < 5 || std::string_view(argv[4]) == "2003");
  if (!result) {
    std::cerr << result.error << '\n';
    return 1;
  }

  std::cout << result.data.dump(2, ' ', false, ore::script::Json::error_handler_t::replace) << '\n';
  return std::cout.good() ? 0 : 1;
}
