#include "terminal/panes.h"

#include <algorithm>
#include <utility>

namespace mandua {
namespace {

std::unique_ptr<Pane>& Slot(std::unique_ptr<Pane>& root, Pane& pane) {
  if (pane.parent == nullptr) return root;
  return pane.parent->first.get() == &pane ? pane.parent->first
                                           : pane.parent->second;
}

void AddLeaves(Pane& pane, std::vector<Pane*>& leaves) {
  if (pane.kind == PaneLayout::Kind::kTabs) {
    leaves.push_back(&pane);
    return;
  }
  AddLeaves(*pane.first, leaves);
  AddLeaves(*pane.second, leaves);
}

}  // namespace

std::vector<Pane*> Leaves(Pane& pane) {
  std::vector<Pane*> leaves;
  AddLeaves(pane, leaves);
  return leaves;
}

bool Holds(const Pane& whole, const Pane& part) {
  for (const Pane* at = &part; at != nullptr; at = at->parent) {
    if (at == &whole) return true;
  }
  return false;
}

Pane& SplitPane(std::unique_ptr<Pane>& root, Pane& pane, DropZone side) {
  const bool before = side == DropZone::kLeft || side == DropZone::kTop;
  const bool columns = side == DropZone::kLeft || side == DropZone::kRight;
  auto split = std::make_unique<Pane>();
  auto added = std::make_unique<Pane>();
  Pane& created = *added;
  split->kind = columns ? PaneLayout::Kind::kColumns : PaneLayout::Kind::kRows;
  split->parent = pane.parent;
  auto& slot = Slot(root, pane);
  auto old = std::move(slot);
  old->parent = added->parent = split.get();
  split->first = std::move(before ? added : old);
  split->second = std::move(before ? old : added);
  slot = std::move(split);
  return created;
}

Pane& ClosePane(std::unique_ptr<Pane>& root, Pane& pane) {
  Pane& split = *pane.parent;
  auto kept =
      std::move(split.first.get() == &pane ? split.second : split.first);
  kept->parent = split.parent;
  Pane& neighbour = *Leaves(*kept).front();
  auto& slot = Slot(root, split);
  slot = std::move(kept);
  return neighbour;
}

std::unique_ptr<Tab> TakeTab(Pane& pane, const Tab& tab) {
  const auto at = std::find_if(pane.tabs.begin(), pane.tabs.end(),
                               [&](const auto& candidate) {
                                 return candidate.get() == &tab;
                               });
  if (at == pane.tabs.end()) return nullptr;
  const auto index = static_cast<std::size_t>(at - pane.tabs.begin());
  auto taken = std::move(*at);
  pane.tabs.erase(at);
  if (pane.shown == taken.get()) {
    pane.shown = pane.tabs.empty()
                     ? nullptr
                     : pane.tabs[std::min(index, pane.tabs.size() - 1)].get();
  }
  return taken;
}

std::optional<int> FirstPart(const Pane& pane, int length) {
  const int least =
      pane.kind == PaneLayout::Kind::kColumns ? kPaneColumns : kPaneRows;
  if (length < 2 * least) return std::nullopt;
  return std::clamp((length * pane.share + 500) / 1000, least, length - least);
}

bool CanSplit(const Pane& pane, DropZone side) {
  if (pane.box.IsEmpty()) return true;
  const bool columns = side == DropZone::kLeft || side == DropZone::kRight;
  return columns ? pane.box.x_max - pane.box.x_min >= 2 * kPaneColumns
                 : pane.box.y_max - pane.box.y_min >= 2 * kPaneRows;
}

std::optional<PaneLayout> Describe(const Pane& pane, bool previews) {
  PaneLayout layout;
  if (pane.kind == PaneLayout::Kind::kTabs) {
    for (const auto& tab : pane.tabs) {
      if (!tab->kept && !previews) continue;
      layout.notes.push_back(tab->session.Id());
      if (tab.get() == pane.shown) layout.shown = tab->session.Id();
    }
    if (layout.notes.empty()) return std::nullopt;
    if (layout.shown.empty()) layout.shown = layout.notes.back();
    return layout;
  }
  auto first = Describe(*pane.first, previews);
  auto second = Describe(*pane.second, previews);
  if (!first) return second;
  if (!second) return first;
  layout.kind = pane.kind;
  layout.share = pane.share;
  layout.parts.push_back(std::move(*first));
  layout.parts.push_back(std::move(*second));
  return layout;
}

}  // namespace mandua
