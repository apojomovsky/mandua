#pragma once

#include <compare>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

namespace mandua {

/** @brief What drawing a diagram gave. */
struct Drawing {
  /** @brief A PNG or SVG file, or lines of text; empty if it could not be
   * drawn. */
  std::string content;
  /** @brief Columns that lines of text take in a terminal. */
  int columns = 0;
  /** @brief Why it could not be drawn, for the user. */
  std::string problem;
};

/** @brief Colours for a diagram, as `#rrggbb`. */
struct DiagramColours {
  /** @brief What is behind it. */
  std::string surface;
  /** @brief Inside of boxes. */
  std::string fill;
  /** @brief Outline of boxes. */
  std::string outline;
  /** @brief Arrows and other lines. */
  std::string line;
  /** @brief Text. */
  std::string text;

  /** @brief Compares all colours. */
  auto operator<=>(const DiagramColours&) const = default;
};

/** @brief How the picture of a diagram has to look. */
struct PictureLook {
  /** @brief Whether it goes on a dark background; its own is transparent. */
  bool dark = false;
  /** @brief Pixels for each unit of the diagram, whose text has 16. */
  double scale = 1;
  /** @brief Widest it can be, in pixels, or 0 for any width. */
  int width = 0;
  /** @brief Colours instead of those of Mermaid, unless it chooses a theme. */
  std::optional<DiagramColours> colours = std::nullopt;
};

/** @brief Draws Mermaid diagrams, remembering the last ones.
 *
 * Neither files nor the network are used, whatever a diagram asks for.
 */
class Diagrams {
 public:
  /** @brief Gets ready, without doing any work yet.
   * @param fonts Font files for pictures. Those of the system are used if there
   * are none, or for text that they cannot show.
   */
  explicit Diagrams(std::vector<std::filesystem::path> fonts = {});
  ~Diagrams();

  /** @brief Reads the fonts beforehand, those of the system included.
   *
   * Drawing pays it the first time a diagram needs letters that the given
   * fonts lack; calling this from another thread at the start pays it there.
   * Meanwhile, only a drawing that needs those of the system waits for them.
   */
  void Prepare();
  Diagrams(const Diagrams&) = delete;
  Diagrams& operator=(const Diagrams&) = delete;

  /** @brief Draws a diagram as a picture.
   * @param source Mermaid source.
   * @param look How it has to look.
   * @return PNG file, or why there is none.
   */
  std::shared_ptr<const Drawing> Picture(const std::string& source,
                                         const PictureLook& look);

  /** @brief Draws a diagram for paper, sharp at any size.
   * @param source Mermaid source.
   * @param colours Colours for a light background.
   * @return SVG file, or why there is none.
   */
  std::shared_ptr<const Drawing> Vector(const std::string& source,
                                        const DiagramColours& colours);

  /** @brief Draws a diagram with characters.
   * @param source Mermaid source.
   * @param columns Width to fit in, or 0 for any width.
   * @return Lines of text, wider than asked for if it cannot be helped.
   */
  std::shared_ptr<const Drawing> Text(const std::string& source, int columns);

 private:
  class Engine;
  struct Memory;
  // Source, day, dark, scale, width and colours; the scale of text is 0,
  // and that of drawings for paper is less.
  using Key = std::tuple<std::string, std::string, bool, double, int,
                         std::optional<DiagramColours>>;

  template <typename Draw>
  std::shared_ptr<const Drawing> Remember(const Key& key, Draw draw);
  template <typename Draw, typename Status>
  Drawing WithFonts(Draw draw, const Status& status, const Engine*& engine);

  // Reads them if nobody did.
  const Engine& SystemFonts();
  Drawing DrawVector(const std::string& source, const DiagramColours& colours);
  Drawing DrawPicture(const std::string& source, const PictureLook& look);
  Drawing DrawText(const std::string& source, int columns);

  std::vector<std::filesystem::path> fonts_;
  // For text and pictures, and for pictures with other fonts.
  std::unique_ptr<Engine> engine_;
  std::unique_ptr<Engine> system_;
  std::unique_ptr<Memory> memory_;
  // One drawing at a time, so that preparing apart cannot meet one.
  std::mutex mutex_;
  // Only for `system_`. Taken after the other one, or alone.
  std::mutex system_mutex_;
};

}  // namespace mandua
