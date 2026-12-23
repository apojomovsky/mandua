#include "mandua/edit_session.h"

#include <utility>

#include "mandua/text.h"

namespace mandua {

bool EditSession::Open(std::string_view id) {
  const std::string target(id);
  auto contents = workspace_.Read(target);
  Close();
  if (!contents) return false;
  id_ = target;
  Load(std::move(*contents));
  return true;
}

void EditSession::Close() {
  id_.clear();
  contents_.clear();
  read_only_ = false;
}

const std::string& EditSession::Rename(std::string_view name,
                                       std::vector<std::string>* relinked) {
  id_ = workspace_.Rename(id_, name, relinked);
  // Moving a note can rewrite its links.
  Refresh();
  return id_;
}

bool EditSession::Follow(std::string_view id) {
  id_ = id;
  return Refresh();
}

std::optional<SaveResult> EditSession::Save(std::string_view edited) {
  if (id_.empty() || read_only_ || edited == contents_) return std::nullopt;
  auto result = workspace_.Save(id_, contents_, edited);
  id_ = result.id;
  contents_ = edited;
  return result;
}

bool EditSession::Refresh() {
  if (id_.empty()) return false;
  auto contents = workspace_.Read(id_);
  if (!contents) {
    Close();
    return true;
  }
  if (*contents == contents_) return false;
  Load(std::move(*contents));
  return true;
}

void EditSession::Load(std::string contents) {
  contents_ = std::move(contents);
  read_only_ =
      !IsValidUtf8(contents_) || contents_.find('\0') != std::string::npos;
}

}  // namespace mandua
