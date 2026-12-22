#include "gui/logo.h"

#include <wx/icon.h>

#include "mandua_logo.h"

namespace mandua::gui {

wxBitmapBundle Logo(int size) {
  return wxBitmapBundle::FromSVG(kIconSvg, wxSize(size, size));
}

wxIconBundle LogoIcons() {
  const wxBitmapBundle logo = Logo(256);
  wxIconBundle icons;
  for (const int size : {16, 24, 32, 48, 64, 128, 256}) {
    wxIcon icon;
    icon.CopyFromBitmap(logo.GetBitmap(wxSize(size, size)));
    icons.AddIcon(icon);
  }
  return icons;
}

}  // namespace mandua::gui
