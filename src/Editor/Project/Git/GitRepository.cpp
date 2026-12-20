#include "Editor/Project/Git/GitRepository.hpp"
#include <algorithm>
#include <cctype>
#include <string_view>

namespace editor::git {
namespace {
namespace fs = std::filesystem;

fs::path rootOf(const fs::path& directory) {
  if (directory.empty()) {
    return {};
  }

  std::error_code ec;
  auto root = fs::canonical(directory, ec);
  if (ec || !fs::is_directory(root, ec)) {
    return {};
  }

  auto marker = fs::symlink_status(root / ".git", ec);
  if (ec || (!fs::is_directory(marker) && !fs::is_regular_file(marker))) {
    return {};
  }

  return root;
}

std::string line(const Output& output) {
  if (!output) {
    return {};
  }

  auto value = output.out;
  if (value.ends_with('\n')) {
    value.pop_back();
  }

  return value;
}

std::string_view take(std::string_view& text, char delimiter = '\0') {
  const auto end = text.find(delimiter);
  auto part = text.substr(0, end);
  text.remove_prefix(end == text.npos ? text.size() : end + 1);
  return part;
}

bool safeConfig(const Process& git) {
  // A repository can specify shell commands even for a status refresh
  // (e.g. a clean filter). Reject these before opening the work tree.
  auto config = git.run({"config", "--show-scope", "--no-includes", "--name-only", "--null", "--list"});
  if (!config) {
    return false;
  }

  std::string_view keys = config.out;
  while (!keys.empty()) {
    auto scope = take(keys);
    auto name = take(keys);
    if (scope != "local" && scope != "worktree") {
      continue;
    }

    for (auto prefix : {"filter.",
                        "include.",
                        "includeif.",
                        "credential.",
                        "difftool.",
                        "mergetool.",
                        "gpg.",
                        "core.sshcommand",
                        "core.gitproxy",
                        "core.alternaterefscommand",
                        "core.askpass",
                        "core.worktree",
                        "core.attributesfile",
                        "url.",
                        "http.",
                        "protocol.",
                        "submodule.",
                        "extensions.partialclone",
                        "push.pushoption",
                        "ssh.",
                        "transfer.credentialsinurl"}) {
      if (name.starts_with(prefix)) {
        return false;
      }
    }

    if (name.starts_with("remote.") && !(name.ends_with(".url") || name.ends_with(".pushurl") || name.ends_with(".fetch") || name.ends_with(".prune") || name.ends_with(".tagopt"))) {
      return false;
    }

    if (name.starts_with("branch.") && (name.ends_with(".mergeoptions") || name.ends_with(".pushremote"))) {
      return false;
    }

    if (name.ends_with(".command") || name.ends_with(".textconv") || name.ends_with(".driver")) {
      return false;
    }
  }

  return true;
}

std::string endpoint(const Process& git, const std::string& remote, bool push) {
  std::vector<std::string> args{"remote", "get-url", "--all"};
  if (push) {
    args.emplace_back("--push");
  }

  args.push_back(remote);
  auto value = line(git.run(std::move(args)));
  // One explicit endpoint only. Do not accept remote-helper syntax.
  if (value.empty() || value.front() == '-' || value.contains("::") || value.find_first_of("\r\n") != value.npos) {
    return {};
  }

  if (value.contains("://") && value.substr(value.find("://") + 3).contains('@') && value.starts_with("https://")) {
    return {};
  }

  if (value.contains("://") && !value.starts_with("https://") && !value.starts_with("ssh://") && !value.starts_with("file://")) {
    return {};
  }

  return value;
}

Result fail(Failure failure) {
  return {.failure = failure};
}

Result failed(const Output& output) {
  return {.detail = output.error, .failure = output.truncated ? Failure::Limit : Failure::Git};
}

bool parseStatus(std::string_view text, Snapshot& state) {
  while (!text.empty()) {
    auto record = take(text);
    if (record.size() < 4 || record[2] != ' ') {
      return false;
    }

    Change entry{std::string(record.substr(3)), record[0], record[1]};
    if (entry.conflict()) {
      state.conflicts = true;
    }

    state.changes.push_back(std::move(entry));
  }

  return true;
}

bool validRow(int row, size_t count) {
  return row >= 0 && size_t(row) < count;
}
} // namespace

Repository::Repository(const fs::path& directory, std::stop_token stop)
: m_root(rootOf(directory))
, m_git(m_root, stop) {}

Result Repository::read() const {
  if (m_root.empty() || rootOf(m_root) != m_root) {
    return fail(Failure::Unavailable);
  }

  auto top = line(m_git.run({"rev-parse", "--show-toplevel"}));
  if (top.empty()) {
    return fail(Failure::Unavailable);
  }

  std::error_code ec;
  if (!fs::equivalent(m_root, fs::path(std::u8string(top.begin(), top.end())), ec)) {
    return fail(Failure::Unavailable);
  }

  if (!safeConfig(m_git)) {
    return fail(Failure::UnsafeConfig);
  }

  Result result;
  auto& state = result.state;
  auto status = m_git.run({"status", "--porcelain=v1", "--untracked-files=all", "--ignore-submodules=all", "--no-renames", "-z"});
  if (!status) {
    return failed(status);
  }

  if (!parseStatus(status.out, state)) {
    return fail(Failure::Invalid);
  }

  // A manually resolved index can look clean during a merge or rebase.
  // Never finish someone else's operation from this dialog.
  const auto gitdir = line(m_git.run({"rev-parse", "--absolute-git-dir"}));
  if (gitdir.empty()) {
    return fail(Failure::Unavailable);
  }

  const fs::path metadata(std::u8string(gitdir.begin(), gitdir.end()));
  for (auto name : {"MERGE_HEAD", "CHERRY_PICK_HEAD", "REVERT_HEAD", "rebase-merge", "rebase-apply", "sequencer"}) {
    if (fs::exists(metadata / name, ec) || ec) {
      state.conflicts = true;
    }
  }

  state.root = m_root;
  state.head = line(m_git.run({"rev-parse", "--verify", "HEAD"}));
  state.branch = line(m_git.run({"symbolic-ref", "--short", "-q", "HEAD"}));
  auto cached = m_git.run({"diff", "--cached", "--raw", "--no-abbrev", "--no-ext-diff", "--no-textconv", "--no-renames", "-z"});
  if (!cached) {
    return failed(cached);
  }

  state.stagedState = std::move(cached.out);
  if (!state.branch.empty()) {
    const auto tracking = m_git.run({"for-each-ref", "--count=1", "--format=%(upstream:remotename)%00%(upstream:remoteref)", "refs/heads/" + state.branch});
    auto info = line(tracking);
    std::string_view parts = info;
    auto remote = take(parts);
    if (!remote.empty() && remote[0] != '-' && remote != "." && parts.starts_with("refs/heads/")) {
      state.remote = remote;
      state.upstream = parts;
      state.fetchUrl = endpoint(m_git, state.remote, false);
      state.pushUrl = endpoint(m_git, state.remote, true);
    }
  }

  if (!state.head.empty()) {
    auto history = m_git.run({"log", "-100", "--no-show-signature", "-z", "--format=%H%x00%cs%x00%s", "HEAD", "--"});
    if (!history) {
      return failed(history);
    }

    std::string_view rows = history.out;
    while (!rows.empty()) {
      Commit commit;
      commit.id = take(rows);
      commit.date = take(rows);
      commit.subject = take(rows);
      state.history.push_back(std::move(commit));
    }
  }

  return result;
}

Result Repository::execute(Operation operation, const Snapshot& expected, int row, const std::string& message) const {
  auto result = read();
  if (!result || operation == Operation::Refresh) {
    return result;
  }

  auto& state = result.state;
  auto error = [&](Failure failure) {
    result.failure = failure;
    return std::move(result);
  };

  if (expected.root != state.root || expected.head != state.head || expected.branch != state.branch || expected.changes != state.changes || expected.stagedState != state.stagedState) {
    return error(Failure::Changed);
  }

  bool preview = operation == Operation::Diff || operation == Operation::History;
  if (!preview && state.conflicts) {
    return error(Failure::Conflict);
  }

  Output output;
  if (operation == Operation::History) {
    if (!validRow(row, state.history.size())) {
      return error(Failure::Invalid);
    }

    output = m_git.run({"show", "--format=medium", "--no-color", "--no-ext-diff", "--no-textconv", "--no-show-signature", state.history[row].id, "--"});
  } else if (operation == Operation::Pull || operation == Operation::Push) {
    if (!state.tracking() || state.remote != expected.remote || state.upstream != expected.upstream || state.fetchUrl != expected.fetchUrl || state.pushUrl != expected.pushUrl) {
      return error(Failure::Changed);
    }

    if (operation == Operation::Pull) {
      if (state.fetchUrl.empty()) {
        return error(Failure::Invalid);
      }

      if (!state.changes.empty()) {
        return error(Failure::Dirty);
      }

      // Fetch separately so a fast-forward cannot overwrite an ignored file.
      output = m_git.run({"fetch", "--no-recurse-submodules", "--no-tags", "--refmap=", "--", state.fetchUrl, state.upstream});
      if (output) {
        const auto fetched = line(m_git.run({"rev-parse", "--verify", "FETCH_HEAD^{commit}"}));
        auto fresh = read();
        if (!fresh || fetched.empty() || fresh.state.head != state.head || fresh.state.branch != state.branch || fresh.state.conflicts || !fresh.state.changes.empty()) {
          return error(Failure::Changed);
        }

        output = m_git.run({"merge", "--ff-only", "--no-overwrite-ignore", "--no-autostash", "--no-edit", "--", fetched});
      }
    } else {
      if (state.pushUrl.empty() || state.head.empty()) {
        return error(Failure::Invalid);
      }

      output = m_git.run({"push", "--no-follow-tags", "--recurse-submodules=no", "--", state.pushUrl, state.head + ":" + state.upstream});
    }
  } else if (operation == Operation::Commit) {
    if (message.find_first_not_of(" \t\r\n") == message.npos || message.contains('\0') || state.stagedState.empty()) {
      return error(Failure::Invalid);
    }

    output = m_git.run({"commit", "--no-gpg-sign", "--no-verify", "-m", message});
  } else {
    if (!validRow(row, state.changes.size())) {
      return error(Failure::Invalid);
    }

    auto& file = state.changes[row];
    if (operation == Operation::Stage) {
      if (!file.unstaged()) {
        return error(Failure::Invalid);
      }

      output = m_git.run({"add", "--", file.path});
    } else if (operation == Operation::Unstage) {
      if (!file.staged()) {
        return error(Failure::Invalid);
      }

      // Both commands touch the index only, including on an unborn branch.
      output = state.head.empty() ? m_git.run({"rm", "--cached", "--", file.path}) : m_git.run({"restore", "--staged", "--", file.path});
    } else if (operation == Operation::Diff) {
      if (file.index == '?') {
        output = m_git.run({"diff", "--no-ext-diff", "--no-textconv", "--no-index", "--", "/dev/null", file.path});
        if (output.code == 1) {
          output.code = 0;
        }
      } else {
        if (file.staged()) {
          output = m_git.run({"diff", "--cached", "--no-ext-diff", "--no-textconv", "--", file.path});
          if (!output) {
            return failed(output);
          }
        }

        if (file.unstaged()) {
          auto working = m_git.run({"diff", "--no-ext-diff", "--no-textconv", "--", file.path});
          if (!working) {
            return failed(working);
          }

          output.code = 0;
          output.out += working.out;
        }
      }
    } else {
      return error(Failure::Invalid);
    }
  }

  if (!preview) {
    result = read();
  }

  if (!output) {
    result.failure = output.truncated ? Failure::Limit : Failure::Git;
    result.detail = std::move(output.error);
  } else {
    result.detail = std::move(output.out);
  }

  return result;
}
} // namespace editor::git
