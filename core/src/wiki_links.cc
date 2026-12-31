#include "mandua/wiki_links.h"

#include <md4c.h>

#include <algorithm>
#include <functional>
#include <stdexcept>
#include <tuple>

#include "mandua/language.h"

namespace mandua {
namespace {

struct Finder {
  std::string_view source;
  std::vector<WikiLink> links;
  bool pending = false;
  std::size_t counted = 0;
  std::size_t line = 1;

  // The first text of a link lies inside its brackets.
  void Add(std::size_t inside) {
    const auto begin = source.rfind("[[", inside);
    const auto close = source.find("]]", inside);
    if (begin == std::string_view::npos || close == std::string_view::npos) {
      return;
    }
    auto target = source.substr(begin + 2, close - begin - 2);
    target = target.substr(0, target.find('|'));
    // Tables escape the bar.
    if (target.ends_with('\\')) target.remove_suffix(1);
    line += static_cast<std::size_t>(
        std::count(source.begin() + counted, source.begin() + begin, '\n'));
    counted = begin;
    links.push_back({begin, close + 2, std::string(target), line});
  }
};

int Block(MD_BLOCKTYPE, void*, void*) {
  return 0;
}

int Enter(MD_SPANTYPE type, void*, void* data) {
  if (type == MD_SPAN_WIKILINK) static_cast<Finder*>(data)->pending = true;
  return 0;
}

int Leave(MD_SPANTYPE type, void*, void* data) {
  if (type == MD_SPAN_WIKILINK) static_cast<Finder*>(data)->pending = false;
  return 0;
}

int Text(MD_TEXTTYPE, const MD_CHAR* text, MD_SIZE, void* data) {
  auto& finder = *static_cast<Finder*>(data);
  if (!finder.pending) return 0;
  // Some text, such as line breaks, is not part of the source.
  const std::less<const char*> before;
  const char* first = finder.source.data();
  if (before(text, first) || !before(text, first + finder.source.size())) {
    return 0;
  }
  finder.pending = false;
  finder.Add(static_cast<std::size_t>(text - first));
  return 0;
}

char Lower(char c) {
  return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

std::string Lowercase(std::string_view text) {
  std::string result(text);
  std::transform(result.begin(), result.end(), result.begin(), Lower);
  return result;
}

std::string_view Name(std::string_view id) {
  return id.substr(id.find_last_of('/') + 1);
}

std::string_view Folder(std::string_view id) {
  const auto slash = id.find_last_of('/');
  return slash == std::string_view::npos ? std::string_view()
                                         : id.substr(0, slash + 1);
}

std::string_view Trim(std::string_view text) {
  const auto first = text.find_first_not_of(" \t");
  if (first == std::string_view::npos) return {};
  return text.substr(first, text.find_last_not_of(" \t") - first + 1);
}

std::string_view WithoutExtension(std::string_view target) {
  target = Trim(target);
  if (target.ends_with(".md")) target.remove_suffix(3);
  return target;
}

}  // namespace

std::vector<WikiLink> FindWikiLinks(std::string_view source) {
  // Most notes have none, and parsing them all would slow renaming down.
  if (source.find("[[") == std::string_view::npos) return {};
  MD_PARSER parser{};
  parser.flags = MD_FLAG_TABLES | MD_FLAG_TASKLISTS | MD_FLAG_STRIKETHROUGH |
                 MD_FLAG_PERMISSIVEAUTOLINKS | MD_FLAG_NOHTML |
                 MD_FLAG_WIKILINKS;
  parser.enter_block = Block;
  parser.leave_block = Block;
  parser.enter_span = Enter;
  parser.leave_span = Leave;
  parser.text = Text;
  Finder finder{source, {}};
  if (md_parse(source.data(), static_cast<MD_SIZE>(source.size()), &parser,
               &finder) != 0) {
    throw std::runtime_error(Tr("Cannot read this Markdown"));
  }
  return std::move(finder.links);
}

LinkResolver::LinkResolver(const std::vector<std::string>& ids) {
  for (const auto& id : ids) {
    ids_[Lowercase(id)].push_back(id);
    names_[Lowercase(Name(id))].push_back(id);
  }
}

std::optional<std::string> LinkResolver::Match(std::string_view from,
                                               std::string_view name) const {
  if (name.empty()) return std::nullopt;
  const std::string wanted = Lowercase(name);
  if (const auto found = ids_.find(wanted); found != ids_.end()) {
    const auto& same = found->second;
    const auto exact = std::find(same.begin(), same.end(), name);
    return exact != same.end() ? *exact : same.front();
  }
  const auto found = names_.find(std::string(Name(wanted)));
  if (found == names_.end()) return std::nullopt;
  const std::string* best = nullptr;
  const auto rank = [&](const std::string& id) {
    return std::make_tuple(!id.ends_with(name), Folder(id) != Folder(from),
                           std::count(id.begin(), id.end(), '/'),
                           std::string_view(id));
  };
  const std::string suffix = "/" + wanted;
  for (const auto& id : found->second) {
    if (wanted.find('/') != std::string::npos &&
        !Lowercase(id).ends_with(suffix)) {
      continue;
    }
    if (best == nullptr || rank(id) < rank(*best)) best = &id;
  }
  if (best == nullptr) return std::nullopt;
  return *best;
}

std::optional<std::string> LinkResolver::Resolve(
    std::string_view from, std::string_view target) const {
  // A name may itself contain `#`, as in "C#".
  if (auto found = Match(from, WithoutExtension(target))) return found;
  const auto hash = target.find('#');
  if (hash == std::string_view::npos) return std::nullopt;
  if (Trim(target.substr(0, hash)).empty()) return std::string(from);
  return Match(from, WithoutExtension(target.substr(0, hash)));
}

std::string LinkResolver::Heading(std::string_view from,
                                  std::string_view target) const {
  const auto hash = target.find('#');
  if (hash == std::string_view::npos || Match(from, WithoutExtension(target))) {
    return {};
  }
  return std::string(Trim(target.substr(hash + 1)));
}

std::string LinkResolver::NameFor(std::string_view id,
                                  std::string_view from) const {
  const auto name = Name(id);
  if (Match(from, name) == id) return std::string(name);
  return std::string(id);
}

std::string NewLinkedNote(std::string_view from, std::string_view target) {
  const auto name = WithoutExtension(target.substr(0, target.find('#')));
  if (name.empty()) return {};
  if (name.find('/') != std::string_view::npos) return std::string(name);
  return std::string(Folder(from)) + std::string(name);
}

std::string Retarget(std::string_view source, const std::string& from,
                     const LinkResolver& before, const LinkResolver& after,
                     const Renames& renames) {
  std::string result(source);
  const auto links = FindWikiLinks(source);
  const std::string from_after = renames(from);
  // Backwards, so that earlier positions stay valid.
  for (auto link = links.rbegin(); link != links.rend(); ++link) {
    const auto was = before.Resolve(from, link->target);
    if (!was) continue;
    const std::string expected = renames(*was);
    if (after.Resolve(from_after, link->target) == expected) continue;
    // Keep the heading, unless the `#` belonged to the name.
    std::string heading;
    const auto hash = link->target.find('#');
    if (hash != std::string::npos &&
        before.Resolve(from, link->target.substr(0, hash)) == was) {
      heading = link->target.substr(hash);
    }
    const bool nested = link->target.find('/') != std::string::npos;
    const auto name = nested ? expected : after.NameFor(expected, from_after);
    // These would end the link early.
    if (name.find_first_of("[]|") != std::string::npos) continue;
    result.replace(link->begin + 2, link->target.size(), name + heading);
  }
  return result;
}

}  // namespace mandua
