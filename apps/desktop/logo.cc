#include "desktop/logo.h"

#include <wx/icon.h>

#include "desktop/theme.h"
#include "mandua_logo.h"

namespace mandua::gui {

wxBitmapBundle Logo(int size) {
  const bool light = Colours().surface.GetLuminance() > 0.5;
  return wxBitmapBundle::FromSVG(light ? kLogoLightSvg : kLogoDarkSvg,
                                 wxSize(size, size));
}

wxIconBundle LogoIcons() {
  const auto logo = wxBitmapBundle::FromSVG(kIconSvg, wxSize(256, 256));
  wxIconBundle icons;
  for (const int size : {16, 24, 32, 48, 64, 128, 256}) {
    wxIcon icon;
    icon.CopyFromBitmap(logo.GetBitmap(wxSize(size, size)));
    icons.AddIcon(icon);
  }
  return icons;
}

}  // namespace mandua::gui
