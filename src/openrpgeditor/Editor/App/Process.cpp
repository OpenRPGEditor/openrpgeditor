#include "Editor/App/Process.hpp"

Process::Process(const std::filesystem::path& filePath, const std::vector<std::string>& arguments, const bool redirectOutput)
: m_filePath(filePath.generic_string())
, m_arguments(arguments)
, m_redirectOutput(redirectOutput) {}

Process::~Process() {
  if (m_handle) {
    SDL_KillProcess(m_handle, true);
  }
  SDL_DestroyProcess(m_handle);
  SDL_DestroyProperties(m_optionsHandle);
}

bool Process::exec() {
  if (!m_handle) {
    // argv: the program, every argument, then the terminating null.
    m_argumentArray.clear();
    m_argumentArray.reserve(m_arguments.size() + 2);
    m_argumentArray.push_back(m_filePath.c_str());
    for (const auto& argument : m_arguments) {
      m_argumentArray.push_back(argument.c_str());
    }
    m_argumentArray.push_back(nullptr);

    if (m_optionsHandle == 0) {
      m_optionsHandle = SDL_CreateProperties();
    }
    // TODO: add output redirection
    SDL_SetPointerProperty(m_optionsHandle, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, m_argumentArray.data());
    m_handle = SDL_CreateProcessWithProperties(m_optionsHandle);
    if (!m_handle) {
      // Couldn't start: report it as exited instead of running forever.
      m_status = -1;
      return true;
    }
    // Retrieve finalized properties
    m_optionsHandle = SDL_GetProcessProperties(m_handle);
  }
  return SDL_WaitProcess(m_handle, false, &m_status);
}