#include "sync/ssh.h"

#include <sodium.h>

#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <utility>
#include <vector>

#include "mandua/language.h"
#include "mandua/places.h"

#include "sync/ssh_run.h"

namespace mandua::sync {
namespace {

constexpr int kFailed = 255;

std::string Quoted(const std::filesystem::path& path) {
  std::string text = "\"";
  for (const char c : path.generic_string()) {
    if (c == '"' || c == '\\') text += '\\';
    // It would stand for something else.
    if (c == '%') text += '%';
    text += c;
  }
  return text + '"';
}

}  // namespace

Ssh::Ssh(std::string program, Place place, const std::atomic<bool>& cancelled)
    : program_(std::move(program)),
      place_(std::move(place)),
      cancelled_(cancelled) {}

Ssh::~Ssh() {
  sodium_memzero(place_.password.data(), place_.password.size());
}

Ssh::Answer Ssh::Run(const std::string& script) const {
  std::istringstream input(script);
  return Start("sh -s", input, {});
}

void Ssh::Copy(const std::filesystem::path& file, const std::string& to,
               const std::function<void(std::uintmax_t)>& sent) const {
  std::ifstream input(file, std::ios::binary);
  if (!input) throw std::runtime_error(Tr("Cannot read {0}", file.string()));
  // Any shell understands this, and sh does the rest.
  const auto answer =
      Start("sh -c 'umask 077; cat >\"$HOME/" + to + "\"'", input, sent);
  if (answer.status != 0) {
    throw std::runtime_error(
        Tr("That computer could not write the files. Is its disk full?"));
  }
}

void Ssh::ForgetKey(const Place& place) {
  const auto file = CurrentPlaces().state / "known_hosts";
  std::ifstream input(file);
  if (!input) return;
  const auto lower = [](std::string text) {
    for (char& c : text) {
      if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return text;
  };
  const auto host = lower(place.host);
  const auto name =
      place.port == 22 ? host : "[" + host + "]:" + std::to_string(place.port);
  std::string kept;
  for (std::string line; std::getline(input, line);) {
    if (lower(line.substr(0, line.find(' '))) != name) kept += line + '\n';
  }
  input.close();
  auto next = file;
  next += ".new";
  std::ofstream output(next);
  output << kept;
  output.close();
  if (!output) throw std::runtime_error(Tr("Cannot write {0}", next.string()));
  std::filesystem::rename(next, file);
}

bool Ssh::IsPossible() {
  return HasSsh();
}

#if !defined(_WIN32) && (!defined(__linux__) || defined(__ANDROID__))

bool HasSsh() {
  return false;
}

std::unique_ptr<Asked> Keep(const std::string&) {
  return nullptr;
}

std::optional<int> RunSsh(const std::vector<std::string>&,
                          const std::vector<std::string>&, std::istream&,
                          const std::function<void(std::uintmax_t)>&,
                          const std::atomic<bool>&, Ssh::Answer&) {
  throw std::runtime_error(Tr("This is not possible on this device yet"));
}

#endif

Ssh::Answer Ssh::Start(const std::string& command, std::istream& input,
                       const std::function<void(std::uintmax_t)>& sent) const {
  const auto& places = CurrentPlaces();
  std::filesystem::create_directories(places.state);
  std::vector<std::string> words = {program_, "-F", "none", "-T"};
  const auto option = [&words](const std::string& text) {
    words.emplace_back("-o");
    words.push_back(text);
  };
  // New ones are written in the first. What the user knows already from their
  // own ssh counts too, and then the first visit is not blind.
  auto known = Quoted(places.state / "known_hosts");
  // That one may have its key of before, and is not ours to change.
  if (!place_.anew) known += ' ' + Quoted(places.home / ".ssh" / "known_hosts");
  option("UserKnownHostsFile=" + known);
  option("StrictHostKeyChecking=accept-new");
  option("LogLevel=ERROR");
  option("AddressFamily=inet");
  option("ConnectTimeout=10");
  option("ServerAliveInterval=10");
  option("ServerAliveCountMax=3");
  option("ClearAllForwardings=yes");
  option("ForwardAgent=no");
  std::vector<std::string> added = {"LC_ALL=C"};
  std::unique_ptr<Asked> asked;
  if (place_.password.empty()) {
    option("BatchMode=yes");
  } else {
    // Otherwise it would be given for the key of the user, if that has one.
    option("PubkeyAuthentication=no");
    option("PreferredAuthentications=password,keyboard-interactive");
    option("NumberOfPasswordPrompts=1");
    added.emplace_back("SSH_ASKPASS_REQUIRE=force");
    asked = Keep(place_.password);
    if (asked) {
      const auto more = asked->Environment();
      added.insert(added.end(), more.begin(), more.end());
    }
  }
  words.insert(words.end(), {"-p", std::to_string(place_.port), "-l",
                             place_.user, "--", place_.host, command});

  Answer answer;
  const auto ended = RunSsh(words, added, input, sent, cancelled_, answer);
  if (cancelled_) throw Cancelled(Tr("Cancelled. Nothing was changed"));
  const auto silent = [this] {
    return NoAnswer(
        Tr("Nothing answers at {0}. Is it on, and is SSH turned on there?",
           place_.host));
  };
  if (!ended) throw silent();
  answer.status = *ended;
  if (answer.status != kFailed) return answer;
  const auto says = [&answer](const char* text) {
    return answer.error.find(text) != std::string::npos;
  };
  if (says("IDENTIFICATION HAS CHANGED") ||
      says("Host key verification failed")) {
    throw OtherKey(
        Tr("Another computer answers at {0}, or it was installed anew. The "
           "password was not sent. Go on only if you know that its system was "
           "installed anew: otherwise, somebody may be posing as it.",
           place_.host));
  }
  if (says("Permission denied") || says("Too many authentication failures")) {
    throw NotLetIn(
        Tr("{0} did not let you in. It asks for the password of that computer, "
           "not your passphrase.",
           place_.host));
  }
  throw silent();
}

}  // namespace mandua::sync
