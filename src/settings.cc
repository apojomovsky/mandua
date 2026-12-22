#include "mandua/settings.h"

#include <fstream>
#include <stdexcept>
#include <string>

namespace mandua {

Settings LoadSettings(const std::filesystem::path& root) {
  Settings settings;
  std::ifstream input(root / ".mandua/settings");
  std::string line;
  while (std::getline(input, line)) {
    if (line.ends_with('\r')) line.pop_back();
    if (line == "vim=on") settings.vim_mode = true;
  }
  return settings;
}

void SaveSettings(const std::filesystem::path& root, const Settings& settings) {
  std::filesystem::create_directories(root / ".mandua");
  std::ofstream output(root / ".mandua/settings", std::ios::trunc);
  output << "vim=" << (settings.vim_mode ? "on" : "off") << '\n';
  output.close();
  if (!output) throw std::runtime_error("Cannot save the settings");
}

}  // namespace mandua
