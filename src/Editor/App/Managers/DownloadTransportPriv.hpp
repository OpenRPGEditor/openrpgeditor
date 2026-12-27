#ifndef ORE_DOWNLOAD_TRANSPORT_PRIV_HPP
#define ORE_DOWNLOAD_TRANSPORT_PRIV_HPP

#include "Editor/App/Managers/DownloadTransport.hpp"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <span>
#include <stop_token>
#include <string>

namespace editor::download::detail {
// Tests provide the same sequence of bytes as curl, without opening a socket.
using Receive = std::function<Error(std::span<const char>, std::uint64_t)>;
using Fetch = std::function<Error(const std::string&, const std::stop_token&, const Receive&)>;

[[nodiscard]] Catalog catalog(const std::stop_token& stop, const Fetch& request);
[[nodiscard]] Result install(const Package& package, const std::filesystem::path& versions, const std::stop_token& stop, const Report& report, const Fetch& request);
} // namespace editor::download::detail

#endif
