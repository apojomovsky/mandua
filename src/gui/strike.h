#pragma once

#include <wx/html/winpars.h>

namespace mandua::gui {

/** @brief Creates the handler of `<del>`, which the HTML viewer lacks.
 * @return Handler, to be owned by a parser.
 */
wxHtmlTagHandler* NewStrikeHandler();

}  // namespace mandua::gui
