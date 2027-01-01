#pragma once

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <vector>

#include "mandua/language.h"

// Goes back to English, which the other tests expect.
struct Speaking {
  explicit Speaking(std::string_view setting) { mandua::Speak(setting); }
  ~Speaking() { mandua::Speak("en"); }
  Speaking(const Speaking&) = delete;
  Speaking& operator=(const Speaking&) = delete;
};

// Finds texts that were left in English. Only whole words count, and those that
// are the same in both languages, or part of the translation, do not.
inline std::vector<std::string> EnglishIn(std::string_view screen) {
  const auto letter = [](char c) {
    return static_cast<unsigned char>(c) >= 0x80 ||
           std::isalnum(static_cast<unsigned char>(c)) != 0;
  };
  std::vector<std::string> found;
  for (const auto& [english, other] : mandua::Translations()) {
    // Up to the first place to fill in, which holds anything.
    const auto text = english.substr(0, english.find('{'));
    if (std::count_if(text.begin(), text.end(), letter) < 4) continue;
    if (other.find(text) != std::string_view::npos) continue;
    for (auto at = screen.find(text); at != std::string_view::npos;
         at = screen.find(text, at + 1)) {
      const auto end = at + text.size();
      if (letter(text.front()) && at > 0 && letter(screen[at - 1])) continue;
      // The name of a key, such as `Alt+Home`.
      if (at > 0 && screen[at - 1] == '+') continue;
      // Inside the name of a library, such as `qr-code-generator`.
      if (at > 0 && screen[at - 1] == '-' && end < screen.size() &&
          screen[end] == '-') {
        continue;
      }
      if (letter(text.back()) && end < screen.size() && letter(screen[end])) {
        continue;
      }
      found.emplace_back(text);
      break;
    }
  }
  return found;
}
