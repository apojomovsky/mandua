#pragma once

#include <iosfwd>
#include <streambuf>
#include <string>
#include <string_view>
#include <vector>

namespace mandua {

/** @brief Turns whole frames of the screen into what changed since the last.
 *
 * FTXUI writes every cell each time. This reads what it writes, which is only
 * a few codes, and compares it with what the terminal has.
 */
class Frames {
 public:
  /** @brief Takes what was written until a flush.
   * @param written A whole frame, or something else, which is left as it is.
   * @return What to send to the terminal, which may be nothing.
   */
  [[nodiscard]] std::string Next(std::string_view written);

  /** @brief Sends the next frame whole, as the terminal may show other things.
   */
  void Forget();

 private:
  // One cell; the second one of a wide character is empty.
  struct Cell {
    std::string glyph;
    // Codes that give its style from the plain one, and where it leads.
    std::string style;
    std::string link;
    bool operator==(const Cell&) const = default;
  };
  using Row = std::vector<Cell>;
  struct Cursor {
    std::size_t row = 0;
    std::size_t column = 0;
    bool shown = true;
    std::string shape;
    bool operator==(const Cursor&) const = default;
  };
  struct Frame {
    std::vector<Row> rows;
    Cursor cursor;
    bool clear = false;
    // What is not of the frame.
    std::string other;
  };

  [[nodiscard]] static Frame Read(std::string_view written);
  static void Write(const Row& row, std::size_t y, std::size_t begin,
                    std::size_t end, std::string& out);
  static void WriteChanges(const Row& now, const Row& before, std::size_t y,
                           std::string& out);

  // What the terminal shows; no rows if it is not known.
  std::vector<Row> rows_;
  Cursor cursor_;
};

/** @brief Sends only the changes of what is written to a stream, while it
 * exists.
 */
class FrameStream : public std::streambuf {
 public:
  /** @brief Takes the place of the buffer of a stream.
   * @param stream The stream, such as the output of the program; must outlive
   * this.
   */
  explicit FrameStream(std::ostream& stream);
  ~FrameStream() override;
  FrameStream(const FrameStream&) = delete;
  FrameStream& operator=(const FrameStream&) = delete;

  /** @brief Sends the next frame whole. */
  void Forget() { frames_.Forget(); }

 protected:
  /** @brief Keeps a letter until the next flush.
   * @param letter The letter, or the end.
   * @return Anything but the end.
   */
  int_type overflow(int_type letter) override;

  /** @brief Keeps some text until the next flush.
   * @param text Its beginning.
   * @param size Its length.
   * @return The same length.
   */
  std::streamsize xsputn(const char* text, std::streamsize size) override;

  /** @brief Sends what changed.
   * @return 0, or -1 if the terminal takes no more.
   */
  int sync() override;

 private:
  std::ostream& stream_;
  std::streambuf* terminal_;
  std::string written_;
  Frames frames_;
};

}  // namespace mandua
