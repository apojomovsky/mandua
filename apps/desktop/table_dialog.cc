#include "desktop/table_dialog.h"

#include <wx/dcbuffer.h>
#include <wx/display.h>
#include <wx/menu.h>
#include <wx/scrolwin.h>
#include <wx/sizer.h>

#include <algorithm>
#include <functional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "desktop/language.h"
#include "desktop/names.h"
#include "desktop/popup.h"
#include "desktop/question.h"
#include "desktop/theme.h"
#include "desktop/top_row.h"
#ifdef __WXMSW__
#include "desktop/controls_windows.h"
#endif

namespace mandua::gui {
namespace {

using markdown::Side;

constexpr int kWidth = 720;
constexpr int kHeight = 400;
constexpr int kNarrowest = 110;
constexpr int kWidestCell = 320;
// Measured texts that are kept.
constexpr std::size_t kRemembered = 20000;

}  // namespace

// Draws the cells, and has the field over the current one.
class TableDialog::Grid : public wxScrolledWindow {
 public:
  Grid(wxWindow* parent, TableForm& form)
      : wxScrolledWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                         wxBORDER_NONE | wxHSCROLL | wxVSCROLL),
        form_(form) {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetBackgroundColour(Colours().surface);
    SetFont(UiFont(10.5));
    SetScrollRate(1, 1);
    // The field has the keyboard.
    DisableFocusFromKeyboard();
    Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
      Paint();
    });
  }

  void Hold(wxTextCtrl* field) {
    field_ = field;
    row_ = std::max(field->GetBestSize().y, GetCharHeight() + Px(this, 14)) + 1;
  }

  // Finds how wide the columns are, and puts the field in its place.
  void Arrange() {
    across_.assign(1, 0);
    for (std::size_t column = 0; column < form_.Columns(); ++column) {
      int width = Measure(form_.NameOf(column), /*header=*/true);
      for (std::size_t row = 1; row < form_.Rows(); ++row) {
        width = std::max(width, Measure(form_.Cell({row, column}), false));
      }
      // The field needs some more than what is drawn.
      width = std::clamp(width + Px(this, 30), Px(this, kNarrowest),
                         Px(this, kWidestCell));
      across_.push_back(across_.back() + width + 1);
    }
    SetVirtualSize(across_.back() + 1,
                   static_cast<int>(form_.Rows()) * row_ + 1);
    Place();
    Refresh();
  }

  // Scrolls until the current cell shows whole.
  void Reveal() {
    const wxRect cell = Area(form_.Current());
    const wxSize room = GetClientSize();
    const wxPoint start = GetViewStart();
    const auto fit = [](int from, int size, int at, int all) {
      if (from + size > at + all) at = from + size - all;
      return std::min(at, from);
    };
    const wxPoint wanted(fit(cell.x, cell.width + 1, start.x, room.x),
                         fit(cell.y, cell.height + 1, start.y, room.y));
    if (wanted != start) Scroll(wanted);
    Place();
  }

  [[nodiscard]] TableForm::Spot At(const wxPoint& point) const {
    const wxPoint place = CalcUnscrolledPosition(point);
    const auto after =
        std::upper_bound(across_.begin() + 1, across_.end() - 1, place.x);
    return {static_cast<std::size_t>(std::max(place.y, 0) / row_),
            static_cast<std::size_t>(after - across_.begin() - 1)};
  }

 private:
  [[nodiscard]] int Measure(const std::string& text, bool header) {
    if (text.empty()) return 0;
    static std::unordered_map<std::string, int> measured;
    static double size = 0;
    const double points = GetFont().GetFractionalPointSize();
    if (size != points || measured.size() > kRemembered) measured.clear();
    size = points;
    const auto [found, fresh] =
        measured.try_emplace((header ? '1' : '0') + text, 0);
    if (fresh) {
      const wxFont font = header ? GetFont().Bold() : GetFont();
      GetTextExtent(Utf(text), &found->second, nullptr, nullptr, nullptr,
                    &font);
    }
    return found->second;
  }

  // From the top left corner of the table, with its lines around it.
  [[nodiscard]] wxRect Area(TableForm::Spot spot) const {
    const int x = across_[spot.column];
    return {x, static_cast<int>(spot.row) * row_, across_[spot.column + 1] - x,
            row_};
  }

  void Place() {
    const wxRect cell = Area(form_.Current());
    const wxPoint corner = CalcScrolledPosition(cell.GetTopLeft());
    field_->SetSize(corner.x + 1, corner.y + 1, cell.width - 1,
                    cell.height - 1);
  }

  void Paint() {
    wxAutoBufferedPaintDC dc(this);
    UseScaleOf(dc, this);
    const Theme& colours = Colours();
    dc.SetBackground(wxBrush(colours.surface));
    dc.Clear();
    DoPrepareDC(dc);
    const wxPoint start = GetViewStart();
    const wxSize room = GetClientSize();
    const int width = across_.back() + 1;
    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(wxBrush(colours.raised));
    dc.DrawRectangle(0, 0, width, row_);
    const auto first = static_cast<std::size_t>(start.y / row_);
    const std::size_t end = std::min(
        form_.Rows(), static_cast<std::size_t>((start.y + room.y) / row_) + 1);
    for (std::size_t row = first; row < end; ++row) {
      for (std::size_t column = 0; column < form_.Columns(); ++column) {
        const wxRect cell = Area({row, column});
        if (cell.GetRight() < start.x || cell.x > start.x + room.x) continue;
        if (form_.Current() != TableForm::Spot{row, column}) {
          Draw(dc, {row, column}, cell);
        }
      }
    }
    dc.SetBrush(wxBrush(colours.border));
    const int height = static_cast<int>(form_.Rows()) * row_ + 1;
    for (const int x : across_) dc.DrawRectangle(x, 0, 1, height);
    for (std::size_t row = first; row <= end; ++row) {
      dc.DrawRectangle(0, static_cast<int>(row) * row_, width, 1);
    }
  }

  // One line of formatted text, cut where the cell ends.
  void Draw(wxDC& dc, TableForm::Spot spot, const wxRect& cell) {
    const Theme& colours = Colours();
    const bool header = spot.row == 0;
    const bool unnamed = header && form_.Cell(spot).empty();
    auto looks = form_.Looks(spot);
    if (unnamed) {
      looks.assign(1, {});
      looks[0].text = form_.NameOf(spot.column);
    }
    const auto font_of = [&](const markdown::Span& look) {
      wxFont font = GetFont();
      if (look.code) font.SetFaceName("JetBrains Mono");
      if ((header && !unnamed) || look.bold) font.MakeBold();
      if (look.italic) font.MakeItalic();
      if (look.strike) font.MakeStrikethrough();
      return font;
    };
    int width = 0;
    for (const auto& look : looks) {
      dc.SetFont(font_of(look));
      width += dc.GetTextExtent(Utf(look.text)).x;
    }
    const wxRect inside = cell.Deflate(Px(this, 10), 1);
    const int free = std::max(0, inside.width - width);
    const Side side = form_.SideOf(spot.column);
    int x = inside.x + (side == Side::kRight    ? free
                        : side == Side::kCentre ? free / 2
                                                : 0);
    const wxDCClipper clip(dc, inside);
    for (const auto& look : looks) {
      dc.SetFont(font_of(look));
      dc.SetTextForeground(unnamed || look.strike ? colours.muted
                           : !look.link.empty()   ? colours.link
                           : look.code            ? colours.code
                           : header || look.bold  ? colours.bright
                                                  : colours.text);
      wxString text = Utf(look.text);
      const int left = std::max(0, inside.GetRight() + 1 - x);
      // It would also drop blanks at the end, which part words.
      if (dc.GetTextExtent(text).x > left) {
        text = wxControl::Ellipsize(text, dc, wxELLIPSIZE_END, left);
      }
      dc.DrawText(text, x, cell.y + (cell.height + 1 - dc.GetCharHeight()) / 2);
      x += dc.GetTextExtent(text).x;
      if (x > inside.GetRight()) break;
    }
  }

  TableForm& form_;
  wxTextCtrl* field_ = nullptr;
  std::vector<int> across_ = {0, 1};
  int row_ = 1;
};

TableDialog::TableDialog(wxWindow* parent, TableForm& form)
    : wxDialog(parent, wxID_ANY, Tr("Table"), wxDefaultPosition, wxDefaultSize,
               wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
      form_(form) {
  MatchTitleBar(this);
  SetFont(UiFont(10));
  row_ = new wxButton(this, wxID_ANY, Tr("Row..."));
  row_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    Offer(row_, /*columns=*/false);
  });
  column_ = new wxButton(this, wxID_ANY, Tr("Column..."));
  column_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    Offer(column_, /*columns=*/true);
  });
  size_ = new wxStaticText(this, wxID_ANY, "");
  size_->SetForegroundColour(Colours().muted);
  grid_ = new Grid(this, form_);
  field_ = new wxTextCtrl(grid_, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                          wxTE_PROCESS_ENTER);
  field_->SetFont(UiFont(10.5));
  grid_->Hold(field_);
  glide_ = std::make_unique<Glide>(grid_, ScrolledTarget(grid_));
  glide_->Listen(field_);
  notice_ = new wxStaticText(
      this, wxID_ANY,
      Tr("Some rows had text beyond the last column. It is in new columns."));
  notice_->SetForegroundColour(Colours().warning);
  notice_->Show(form_.HadMore());
  auto* close = new wxButton(this, wxID_CANCEL, Tr("Cancel"));
  save_ = new wxButton(this, wxID_OK, Tr("Save Table"));

  auto* top = new wxBoxSizer(wxHORIZONTAL);
  top->Add(row_, 0, wxRIGHT, Px(this, 8));
  top->Add(column_);
  top->AddStretchSpacer(1);
  top->Add(size_, 0, wxALIGN_CENTER_VERTICAL);
  auto* bottom = new wxBoxSizer(wxHORIZONTAL);
  auto* hint = new wxStaticText(
      this, wxID_ANY, Tr("Tab: next cell. Ctrl+T: rows, columns and formats."));
  hint->SetForegroundColour(Colours().muted);
  bottom->Add(hint, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, Px(this, 12));
  bottom->Add(close, 0, wxRIGHT, Px(this, 8));
  bottom->Add(save_);
  auto* rows = new wxBoxSizer(wxVERTICAL);
  rows->Add(top, 0, wxEXPAND | wxALL, Px(this, 16));
  rows->Add(grid_, 1, wxEXPAND | wxLEFT | wxRIGHT, Px(this, 16));
  rows->Add(notice_, 0, wxLEFT | wxRIGHT | wxTOP, Px(this, 16));
  rows->Add(bottom, 0, wxEXPAND | wxALL, Px(this, 16));
  SetSizer(rows);
#ifdef __WXMSW__
  SizeControls(this);
#endif
  // As large as what it is over, and never larger than the screen.
  const wxSize screen = wxDisplay(parent).GetClientArea().GetSize();
  grid_->SetMinSize(wxSize(std::min(Px(this, kWidth), screen.x * 8 / 10),
                           std::min(Px(this, kHeight), screen.y / 2)));
  FitDialog(this);
  CentreOnParent();

  field_->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
    form_.Write(field_->GetValue().utf8_string());
    grid_->Arrange();
    grid_->Reveal();
    ShowSize();
  });
  grid_->Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& event) {
    form_.GoTo(grid_->At(event.GetPosition()));
    ShowTable();
  });
  save_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    Accept();
  });
  close->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    Leave();
  });
  Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent&) {
    Leave();
  });
  Bind(wxEVT_CHAR_HOOK, &TableDialog::HandleKey, this);
  ShowTable();
}

bool TableDialog::Ask() {
  return ShowModal() == wxID_OK;
}

void TableDialog::ShowTable(bool from_start) {
  const TableForm::Spot spot = form_.Current();
  field_->ChangeValue(Utf(form_.Cell(spot)));
  field_->SetHint(spot.row == 0 ? Tr("Column {0}", spot.column + 1)
                                : wxString());
  field_->SetName(Utf(form_.NameOf(spot)));
  NameIt(field_, Utf(form_.NameOf(spot)));
  grid_->Arrange();
  grid_->Reveal();
  ShowSize();
  field_->SetFocus();
  field_->SetInsertionPoint(from_start ? 0 : field_->GetLastPosition());
}

void TableDialog::ShowSize() {
  const wxString size = Utf(form_.Size());
  if (size == size_->GetLabelText()) return;
  size_->SetLabelText(size);
  Layout();
}

void TableDialog::Offer(wxButton* button, bool columns) {
  wxMenu menu;
  const auto add = [&](const wxString& name, const wxString& key, bool enabled,
                       std::function<void()> act) {
    const wxString label = key.empty() ? name : name + "\t" + key;
    auto* item = menu.Append(wxID_ANY, label);
    item->Enable(enabled);
    menu.Bind(
        wxEVT_MENU,
        [this, act = std::move(act)](wxCommandEvent&) {
          act();
          ShowTable();
        },
        item->GetId());
  };
  const auto [row, column] = form_.Current();
  if (columns) {
    const bool room = form_.Columns() < TableForm::kMostColumns;
    add(Tr("Add to the Left"), "", room, [this] {
      form_.AddColumn(/*left=*/true);
    });
    add(Tr("Add to the Right"), "", room, [this] {
      form_.AddColumn();
    });
    menu.AppendSeparator();
    add(Tr("Move Left"), "", column > 0, [this] {
      form_.MoveColumn(-1);
    });
    add(Tr("Move Right"), "", column + 1 < form_.Columns(), [this] {
      form_.MoveColumn(1);
    });
    menu.AppendSeparator();
    const std::pair<Side, const char*> sides[] = {
        {Side::kLeft, Mark("Text to the Left")},
        {Side::kCentre, Mark("Text in the Centre")},
        {Side::kRight, Mark("Text to the Right")}};
    for (const auto& [side, name] : sides) {
      auto* item = menu.AppendCheckItem(wxID_ANY, Tr(name));
      item->Check(form_.SideOf(column) == side);
      menu.Bind(
          wxEVT_MENU,
          [this, side = side](wxCommandEvent&) {
            form_.SetSide(side);
            ShowTable();
          },
          item->GetId());
    }
    menu.AppendSeparator();
    add(Tr("Delete Column"), "", form_.Columns() > 1, [this] {
      form_.DeleteColumn();
    });
  } else {
    add(Tr("Add Above"), "", row > 0, [this] {
      form_.AddRow(/*above=*/true);
    });
    add(Tr("Add Below"), "", true, [this] {
      form_.AddRow();
    });
    menu.AppendSeparator();
    add(Tr("Move Up"), "", row > 1, [this] {
      form_.MoveRow(-1);
    });
    add(Tr("Move Down"), "", row > 0 && row + 1 < form_.Rows(), [this] {
      form_.MoveRow(1);
    });
    menu.AppendSeparator();
    add(Tr("Delete Row"), "", row > 0, [this] {
      form_.DeleteRow();
    });
  }
  const MenuOpen open;
  PopupMenu(&menu, button->GetPosition() + wxPoint(0, button->GetSize().y));
}

void TableDialog::Apply(markdown::Format format) {
  long from = 0;
  long to = 0;
  field_->GetSelection(&from, &to);
  const wxString text = field_->GetValue();
  const auto bytes = [&](long at) {
    return text.Left(static_cast<std::size_t>(at)).utf8_string().size();
  };
  const std::string source = text.utf8_string();
  const auto edit =
      markdown::ApplyFormat(format, source, bytes(from), bytes(to));
  if (!edit) return;
  std::string after = source;
  after.replace(edit->begin, edit->end - edit->begin, edit->text);
  field_->SetValue(Utf(after));
  const auto letters = [&](std::size_t at) {
    return static_cast<long>(Utf(after.substr(0, at)).length());
  };
  field_->SetSelection(letters(edit->selection_begin),
                       letters(edit->selection_end));
}

bool TableDialog::Letter(int key) {
  switch (key) {
    case 'B':
      Apply(markdown::Format::kBold);
      return true;
    case 'I':
      Apply(markdown::Format::kItalic);
      return true;
    case 'K':
      Apply(markdown::Format::kCode);
      return true;
    case 'W':
      Apply(markdown::Format::kLink);
      return true;
    default:
      if (key < 'A' || key > 'Z' || !form_.Letter(static_cast<char>(key))) {
        return false;
      }
      ShowTable();
      return true;
  }
}

bool TableDialog::Move(int key, bool control, bool alt) {
  const TableForm::Spot spot = form_.Current();
  if (alt) {
    if (key == WXK_UP || key == WXK_DOWN) {
      form_.MoveRow(key == WXK_UP ? -1 : 1);
    } else if (key == WXK_LEFT || key == WXK_RIGHT) {
      form_.MoveColumn(key == WXK_LEFT ? -1 : 1);
    } else {
      return false;
    }
    ShowTable();
    return true;
  }
  if (control) {
    if (key == WXK_HOME) {
      form_.GoTo({0, 0});
    } else if (key == WXK_END) {
      form_.GoTo({form_.Rows() - 1, form_.Columns() - 1});
    } else {
      return false;
    }
    ShowTable();
    return true;
  }
  long from = 0;
  long to = 0;
  field_->GetSelection(&from, &to);
  if (key == WXK_UP) {
    if (spot.row > 0) form_.GoTo({spot.row - 1, spot.column});
  } else if (key == WXK_DOWN) {
    form_.GoTo({spot.row + 1, spot.column});
  } else if (key == WXK_LEFT && from == to && from == 0) {
    form_.Back();
  } else if (key == WXK_RIGHT && from == to &&
             from == field_->GetLastPosition()) {
    // Only `Tab` adds a row.
    const bool last =
        spot.row + 1 == form_.Rows() && spot.column + 1 == form_.Columns();
    if (last) return true;
    form_.Next();
    ShowTable(/*from_start=*/true);
    return true;
  } else {
    return false;
  }
  if (form_.Current() != spot) ShowTable();
  return true;
}

void TableDialog::Accept() {
  EndModal(form_.Changed() ? wxID_OK : wxID_CANCEL);
}

void TableDialog::Leave() {
  if (!form_.Changed()) return EndModal(wxID_CANCEL);
  const auto save = Question(this, GetTitle(),
                             {Tr("Save the changes to the table?"), "",
                              Tr("Save Table"), Tr("Discard"), Tr("Go Back")},
                             /*harmless=*/true)
                        .Choose();
  if (save) return EndModal(*save ? wxID_OK : wxID_CANCEL);
  field_->SetFocus();
}

void TableDialog::HandleKey(wxKeyEvent& event) {
  const int key = event.GetKeyCode();
  const bool control = event.ControlDown();
  const bool shift = event.ShiftDown();
  if (key == WXK_CONTROL || key == WXK_SHIFT || key == WXK_ALT) {
    return event.Skip();
  }
  if (std::exchange(chord_, false) && Letter(key)) return;
  if (key == WXK_ESCAPE) return Leave();
  if (key == WXK_F6) {
    return field_->HasFocus() ? save_->SetFocus() : field_->SetFocus();
  }
  if (control && !event.AltDown()) {
    switch (key) {
      case 'S':
        return Accept();
      case 'T':
        chord_ = true;
        return;
      case 'Z':
      case 'Y':
        if (key == 'Y' || shift ? form_.Redo() : form_.Undo()) ShowTable();
        return;
      default:
        break;
    }
  }
  if (!field_->HasFocus()) return event.Skip();
  switch (key) {
    case WXK_TAB:
      if (control) return event.Skip();
      shift ? form_.Back() : form_.Next();
      return ShowTable();
    case WXK_RETURN:
    case WXK_NUMPAD_ENTER:
      if (control) return Accept();
      return form_.Below() ? ShowTable() : save_->SetFocus();
    default:
      if (shift || !Move(key, control, event.AltDown())) event.Skip();
  }
}

}  // namespace mandua::gui
