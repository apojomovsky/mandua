#include "mandua/text.h"

#include <algorithm>
#include <cctype>
#include <cstddef>

namespace mandua {
namespace {

// From U+00C0 and from U+0100; a space for what is no letter.
constexpr std::string_view kLatin =
    "aaaaaaaceeeeiiiidnooooo ouuuuypsaaaaaaaceeeeiiiidnooooo ouuuuypy"
    "aaaaaaccccccccddddeeeeeeeeeegggggggghhhhiiiiiiiiiiiijjkkkllllllllll"
    "nnnnnnnnnoooooooorrrrrrssssssssttttttuuuuuuuuuuuuwwyyyzzzzzzs";
static_assert(kLatin.size() == 0x180 - 0xc0);

// The letters with accents of their own block, as in Guarani and Vietnamese.
char32_t FoldAdditional(char32_t letter) {
  if (letter >= 0x1ea0 && letter <= 0x1eb7) return U'a';
  if (letter >= 0x1eb8 && letter <= 0x1ec7) return U'e';
  if (letter >= 0x1ec8 && letter <= 0x1ecb) return U'i';
  if (letter >= 0x1ecc && letter <= 0x1ee3) return U'o';
  if (letter >= 0x1ee4 && letter <= 0x1ef1) return U'u';
  if (letter >= 0x1ef2 && letter <= 0x1ef9) return U'y';
  return letter;
}

char32_t Fold(char32_t letter) {
  if (letter < 0x80) {
    return letter >= U'A' && letter <= U'Z' ? letter + 32 : letter;
  }
  if (letter >= 0xc0 && letter < 0x180) {
    const char base = kLatin[letter - 0xc0];
    return base == ' ' ? letter : static_cast<char32_t>(base);
  }
  if (letter == 0x2019) return U'\'';
  // Greek and Cyrillic capitals.
  if (letter >= 0x391 && letter <= 0x3a9) return letter + 32;
  if (letter >= 0x410 && letter <= 0x42f) return letter + 32;
  if (letter >= 0x400 && letter <= 0x40f) return letter + 80;
  return FoldAdditional(letter);
}

// Stands for bytes that are not UTF-8, as nobody looks for it.
constexpr char32_t kUnknown = 0xfffd;

struct Decoded {
  char32_t letter;
  std::size_t size;
};

Decoded Decode(std::string_view text, std::size_t at) {
  const auto lead = static_cast<unsigned char>(text[at]);
  const std::size_t size = lead < 0xc2   ? 1
                           : lead < 0xe0 ? 2
                           : lead < 0xf0 ? 3
                           : lead < 0xf5 ? 4
                                         : 1;
  if (lead < 0x80) return {lead, 1};
  if (size == 1 || text.size() - at < size) return {kUnknown, 1};
  char32_t letter = lead & (0x7fU >> size);
  for (std::size_t i = 1; i < size; ++i) {
    const auto next = static_cast<unsigned char>(text[at + i]);
    if ((next & 0xc0U) != 0x80U) return {kUnknown, 1};
    letter = (letter << 6U) | (next & 0x3fU);
  }
  return {letter, size};
}

bool IsWordLetter(char32_t letter) {
  // Beyond ASCII, only the usual punctuation is told apart.
  return (letter >= U'a' && letter <= U'z') ||
         (letter >= U'0' && letter <= U'9') ||
         (letter >= 0xc0 && (letter < 0x2000 || letter > 0x206f));
}

}  // namespace

FoldedText FoldLetters(std::string_view text) {
  FoldedText folded;
  folded.letters.reserve(text.size());
  folded.starts.reserve(text.size() + 1);
  for (std::size_t at = 0; at < text.size();) {
    const auto [letter, size] = Decode(text, at);
    // Accents written apart belong to the letter before.
    const bool accent = letter >= 0x300 && letter <= 0x36f;
    if (!accent || folded.letters.empty()) {
      folded.letters.push_back(Fold(letter));
      folded.starts.push_back(at);
    }
    at += size;
  }
  folded.starts.push_back(text.size());
  return folded;
}

std::vector<std::u32string> FoldWords(std::string_view text) {
  std::vector<std::u32string> words;
  bool inside = false;
  for (const char32_t letter : FoldLetters(text).letters) {
    if (letter <= U' ' || letter == 0xa0) {
      inside = false;
      continue;
    }
    if (!inside) words.emplace_back();
    inside = true;
    words.back().push_back(letter);
  }
  return words;
}

bool StartsWord(const std::u32string& letters, std::size_t at) {
  return IsWordLetter(letters[at]) &&
         (at == 0 || !IsWordLetter(letters[at - 1]));
}

bool IsValidUtf8(std::string_view text) {
  for (std::size_t i = 0; i < text.size();) {
    const auto lead = static_cast<unsigned char>(text[i]);
    if (lead < 0x80) {
      ++i;
      continue;
    }
    const std::size_t length = lead >= 0xf0 ? 4 : lead >= 0xe0 ? 3 : 2;
    if (lead < 0xc2 || lead > 0xf4 || text.size() - i < length) return false;
    char32_t code = lead & (0x7f >> length);
    for (std::size_t k = 1; k < length; ++k) {
      const auto next = static_cast<unsigned char>(text[i + k]);
      if ((next & 0xc0) != 0x80) return false;
      code = (code << 6) | (next & 0x3f);
    }
    const char32_t minimum = length == 2 ? 0x80 : length == 3 ? 0x800 : 0x10000;
    if (code < minimum || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff))
      return false;
    i += length;
  }
  return true;
}

// Sizes stay the same, so that offsets do too.
std::string FoldCase(std::string_view text) {
  std::string folded(text);
  for (std::size_t i = 0; i < folded.size(); ++i) {
    const auto byte = static_cast<unsigned char>(folded[i]);
    if (byte < 0x80) {
      folded[i] = static_cast<char>(std::tolower(byte));
    } else if (i > 0 && static_cast<unsigned char>(folded[i - 1]) == 0xc3 &&
               byte <= 0x9e && byte != 0x97) {
      folded[i] = static_cast<char>(byte + 0x20);
    }
  }
  return folded;
}

std::size_t StartOfLine(std::string_view text, std::size_t line) {
  std::size_t start = 0;
  for (; line > 1; --line) {
    const auto end = text.find('\n', start);
    if (end == std::string_view::npos) break;
    start = end + 1;
  }
  return start;
}

std::size_t KeepPlace(std::string_view before, std::string_view after,
                      std::size_t cursor) {
  cursor = std::min(cursor, before.size());
  const auto shortest = std::min(before.size(), after.size());
  std::size_t same = 0;
  while (same < shortest && before[same] == after[same]) ++same;
  if (cursor <= same && same > 0 && cursor < after.size()) {
    same = cursor;
  } else {
    std::size_t end = 0;
    while (end < shortest - same &&
           before[before.size() - 1 - end] == after[after.size() - 1 - end]) {
      ++end;
    }
    if (cursor >= before.size() - end) {
      return after.size() - (before.size() - cursor);
    }
  }
  while (same > 0 && same < after.size() &&
         (static_cast<unsigned char>(after[same]) & 0xC0U) == 0x80U) {
    --same;
  }
  return same;
}

std::size_t CountCharacters(std::string_view text) {
  return static_cast<std::size_t>(
      std::count_if(text.begin(), text.end(), [](char c) {
        return (static_cast<unsigned char>(c) & 0xC0U) != 0x80U;
      }));
}

std::size_t CountWords(std::string_view text) {
  std::size_t words = 0;
  bool counted = false;
  for (const char c : text) {
    const auto byte = static_cast<unsigned char>(c);
    if (std::isspace(byte)) {
      counted = false;
    } else if (!counted && (byte >= 0x80 || std::isalnum(byte))) {
      counted = true;
      ++words;
    }
  }
  return words;
}

}  // namespace mandua
