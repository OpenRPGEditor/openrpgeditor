#include "Editor/Project/Git/GitProcess.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <memory>
#include <SDL3/SDL_process.h>
#include <thread>

namespace editor::git {
namespace {
namespace fs = std::filesystem;

std::string utf8(const fs::path& file) {
  auto bytes = file.u8string();
  return {bytes.begin(), bytes.end()};
}

fs::path fromUtf8(std::string_view text) {
  return fs::path(std::u8string(text.begin(), text.end()));
}

std::string binary(const fs::path& root) {
  // Windows normally searches the current directory first. Never run a
  // program supplied by a project, even if that folder appears in PATH.
#ifdef _WIN32
  constexpr char delimiter = ';';
  constexpr auto file = "git.exe";
#else
  constexpr char delimiter = ':';
  constexpr auto file = "git";
#endif
  const char* path = SDL_getenv("PATH");
  if (!path) {
    return {};
  }

  std::string_view paths(path);
  while (!paths.empty()) {
    auto end = paths.find(delimiter);
    auto part = paths.substr(0, end);
    paths = end == paths.npos ? std::string_view{} : paths.substr(end + 1);
    fs::path directory = fromUtf8(part);
    if (!directory.is_absolute()) {
      continue;
    }

    std::error_code ec;
    const auto exe = fs::canonical(directory / file, ec);
    if (ec || !fs::is_regular_file(exe, ec)) {
      continue;
    }

    const auto relative = exe.lexically_relative(root);
    if (!relative.empty() && *relative.begin() != "..") {
      continue;
    }

    return utf8(exe);
  }

  return {};
}

struct Properties {
  SDL_PropertiesID id = SDL_CreateProperties();

  ~Properties() {
    SDL_DestroyProperties(id);
  }
};

bool readPipe(SDL_IOStream* pipe, std::string& text, size_t limit) {
  std::array<char, 16384> buffer;
  const size_t count = SDL_ReadIO(pipe, buffer.data(), buffer.size());
  if (count > limit - text.size()) {
    return false;
  }

  text.append(buffer.data(), count);
  return count || SDL_GetIOStatus(pipe) != SDL_IO_STATUS_ERROR;
}
} // namespace

Process::Process(fs::path directory, std::stop_token stop)
: m_root(std::move(directory))
, m_binary(binary(m_root))
, m_stop(stop) {}

Output Process::run(std::vector<std::string> args) const {
  Output result;
  if (m_binary.empty() || m_stop.stop_requested()) {
    return result;
  }

  std::unique_ptr<SDL_Environment, decltype(&SDL_DestroyEnvironment)> env(SDL_CreateEnvironment(true), SDL_DestroyEnvironment);
  if (!env) {
    return result;
  }

  // Do not inherit another checkout's index, hooks, command overrides or
  // work tree when the editor was launched from Git or a development IDE.
  auto* variables = SDL_GetEnvironmentVariables(env.get());
  if (!variables) {
    return result;
  }

  for (auto** item = variables; *item; ++item) {
    std::string name(*item);
    if (auto eq = name.find('='); eq != name.npos) {
      name.resize(eq);
    }

    if (SDL_strncasecmp(name.c_str(), "GIT_", 4) == 0) {
      SDL_UnsetEnvironmentVariable(env.get(), name.c_str());
    }
  }

  SDL_free(variables);
  if (!SDL_SetEnvironmentVariable(env.get(), "GIT_TERMINAL_PROMPT", "0", true) || !SDL_SetEnvironmentVariable(env.get(), "GIT_ALLOW_PROTOCOL", "file:https:ssh", true) ||
      !SDL_SetEnvironmentVariable(env.get(), "GIT_NO_LAZY_FETCH", "1", true) || !SDL_SetEnvironmentVariable(env.get(), "GCM_INTERACTIVE", "Never", true) ||
      !SDL_SetEnvironmentVariable(env.get(), "LC_ALL", "C", true)) {
    return result;
  }

  const auto worktree = utf8(m_root);
  std::vector<const char*> argv{m_binary.c_str(),
                                "--no-pager",
                                "--no-optional-locks",
                                "--literal-pathspecs",
                                "-C",
                                worktree.c_str(),
                                "-c",
                                "core.fsmonitor=false",
                                "-c",
                                "core.hooksPath=/dev/null",
                                "-c",
                                "core.pager=cat",
                                "-c",
                                "color.ui=false",
                                "-c",
                                "submodule.recurse=false",
                                "-c",
                                "maintenance.auto=false",
                                "-c",
                                "gc.auto=0",
                                "-c",
                                "credential.interactive=false",
                                "-c",
                                "diff.external="};
  for (const auto& arg : args) {
    if (arg.contains('\0')) {
      return result;
    }

    argv.push_back(arg.c_str());
  }

  argv.push_back(nullptr);
  Properties properties;
  if (!properties.id || !SDL_SetPointerProperty(properties.id, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, argv.data()) ||
      !SDL_SetPointerProperty(properties.id, SDL_PROP_PROCESS_CREATE_ENVIRONMENT_POINTER, env.get()) ||
      !SDL_SetNumberProperty(properties.id, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_NULL) ||
      !SDL_SetNumberProperty(properties.id, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP) ||
      !SDL_SetNumberProperty(properties.id, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_APP)) {
    return result;
  }

  std::unique_ptr<SDL_Process, decltype(&SDL_DestroyProcess)> process(SDL_CreateProcessWithProperties(properties.id), SDL_DestroyProcess);
  if (!process) {
    return result;
  }

  auto* out = SDL_GetProcessOutput(process.get());
  auto* err = static_cast<SDL_IOStream*>(SDL_GetPointerProperty(SDL_GetProcessProperties(process.get()), SDL_PROP_PROCESS_STDERR_POINTER, nullptr));
  auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
  bool exited = false;
  while (true) {
    auto prior = result.out.size() + result.error.size();
    if (!out || !err || !readPipe(out, result.out, 4 * 1024 * 1024) || !readPipe(err, result.error, 128 * 1024) || std::chrono::steady_clock::now() > deadline || m_stop.stop_requested()) {
      if (!exited) {
        SDL_KillProcess(process.get(), true);
        SDL_WaitProcess(process.get(), true, nullptr);
      }

      result.truncated = true;
      result.code = -1;
      return result;
    }

    if (!exited) {
      exited = SDL_WaitProcess(process.get(), false, &result.code);
    }

    if (exited && SDL_GetIOStatus(out) == SDL_IO_STATUS_EOF && SDL_GetIOStatus(err) == SDL_IO_STATUS_EOF) {
      break;
    }

    if (prior == result.out.size() + result.error.size()) {
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
  }

  return result;
}
} // namespace editor::git
