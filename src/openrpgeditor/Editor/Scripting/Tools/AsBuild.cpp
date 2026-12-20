#include "Editor/Scripting/Plugins/EditorBindings.hpp"
#include "Editor/Scripting/Plugins/PluginUi.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace {
namespace fs = std::filesystem;
using namespace ore::script;

// Registration requires typed receivers, but neither engine executes any script.
struct OfflineEditor {
  std::string mapName() const { return {}; }
  int width() const { return 0; }
  int height() const { return 0; }
};
bool publish(const fs::path& output, std::string_view bytes) {
  auto temporary = output;
  temporary += std::format(".{}.tmp", std::chrono::steady_clock::now().time_since_epoch().count());
  std::ofstream file(temporary, std::ios::binary | std::ios::noreplace);
  if (!file)
    return false;
  file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  file.close();
  std::error_code error;
  if (file) {
    fs::rename(temporary, output, error);
    if (!error)
      return true;
  }
  fs::remove(temporary, error);
  return false;
}
} // namespace

int main(int argc, char** argv) {
  const std::string_view mode = argc > 1 ? argv[1] : "";
  if ((argc != 3 && (argc != 2 || mode == "--check")) || mode == "--help" || (mode.starts_with("-") && mode != "--check")) {
    std::cerr << "Usage: ore_asbuild input.as [output.plug]\n       ore_asbuild --check input.as\n";
    return mode == "--help" ? 0 : 2;
  }
  const bool check = mode == "--check";
  const fs::path input = argv[check ? 2 : 1];
  fs::path output;
  if (!check) {
    if (argc == 3)
      output = argv[2];
    else {
      auto directory = input.parent_path();
      if (directory.filename() == "src")
        directory = directory.parent_path() / "bin";
      output = directory / input.filename();
      output.replace_extension(".plug");
    }
  }
  std::error_code error;
  if (!check && fs::equivalent(input, output, error)) {
    std::cerr << "Refusing to overwrite the input script\n";
    return 1;
  }
  const auto size = fs::file_size(input, error);
  if (error || size == 0 || size > 8 * 1024 * 1024) {
    std::cerr << input << " must be a readable, nonempty script up to 8 MiB\n";
    return 1;
  }
  std::ifstream file(input, std::ios::binary);
  std::string source(size, '\0');
  if (!file.read(source.data(), static_cast<std::streamsize>(size)) || source.contains('\0')) {
    std::cerr << "Cannot read script text from " << input << '\n';
    return 1;
  }
  PluginUi compiler;
  compiler.diagnostics() = glacier::DiagnosticBag([](const auto& entry) { std::cerr << entry.message << '\n'; });
  std::string bytecode;
  OfflineEditor editor;
  if (!compiler.compileScript(source, input.string(), bytecode, [&](Bindings& api) { EditorBindings::bind(api, editor); }))
    return 1;
  if (!check && !output.parent_path().empty())
    fs::create_directories(output.parent_path(), error);
  if (!check && !publish(output, bytecode)) {
    std::cerr << "Cannot save bytecode to " << output << '\n';
    return 1;
  }
  std::cout << "Verified " << bytecode.size() << " bytes for " << input << '\n';
  return 0;
}
