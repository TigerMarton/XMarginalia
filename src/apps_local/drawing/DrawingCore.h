#pragma once

// Drawing core: a 1-bit canvas, thick lines, strokes with undo, and the 2-bit
// BMP the pictures are kept in. Freestanding C++17 with a host suite; the
// screens are DrawingEditor and DrawingActivity.
//
// A picture is only ever black on white, so the canvas is one bit a pixel. The
// file is a plain 2-bit BMP (palette black / two greys / white) so any viewer
// opens it and the firmware's Bitmap class draws it.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace drawing {

constexpr int kSizes[4] = {1, 2, 4, 8};  // pen widths in pixels
constexpr size_t kMaxStrokes = 150;      // older ones are baked in, not undoable
constexpr size_t kMaxPoints = 24000;
constexpr int kBmpHeaderBytes = 70;  // 14 file + 40 info + 16 palette

struct Point {
  int16_t x, y;
};

struct Stroke {
  uint8_t size = 0;  // index into kSizes
  bool erase = false;
  bool wipe = false;  // the Clear button: blank the page, no points
  std::vector<Point> pts;
};

class Canvas {
 public:
  void init(int w, int h);  // white
  int width() const { return w_; }
  int height() const { return h_; }
  bool ink(int x, int y) const;
  void set(int x, int y, bool on);
  void fillAll(bool on);
  void stamp(int cx, int cy, int sizeIdx, bool on);                 // one round dab
  void line(int x0, int y0, int x1, int y1, int sizeIdx, bool on);  // dabs along a line
  bool blank() const;
  const std::vector<uint8_t>& bits() const { return bits_; }
  size_t rowBytes() const { return static_cast<size_t>((w_ + 7) / 8); }

 private:
  int w_ = 0, h_ = 0;
  std::vector<uint8_t> bits_;
};

// What is drawn = base + strokes. Undo drops the last stroke and replays.
class Drawing {
 public:
  void init(int w, int h);
  Canvas& canvas() { return cur_; }
  const Canvas& canvas() const { return cur_; }

  void begin(int x, int y, int sizeIdx, bool erase);  // pen down
  void extend(int x, int y);                          // pen moves (draws the segment)
  void end();                                         // pen up
  bool undo();                                        // false when nothing to undo
  void clear();                                       // blank page, itself undoable
  bool canUndo() const { return !strokes_.empty(); }
  bool modified() const { return modified_; }
  void markSaved() { modified_ = false; }
  void loadBase(const Canvas& c);  // a picture opened from disk

 private:
  void replay();
  void bake();  // fold the oldest stroke into base when the history is long
  Canvas base_, cur_;
  std::vector<Stroke> strokes_;
  size_t points_ = 0;
  bool down_ = false;
  bool modified_ = false;
};

// BMP file I/O, row by row so no whole-file buffer is needed.
void bmpHeader(int w, int h, uint8_t out[kBmpHeaderBytes]);
size_t bmpRowStride(int w);                               // bytes per file row
void bmpEncodeRow(const Canvas& c, int y, uint8_t* out);  // y = canvas row, out = stride bytes
bool bmpParseHeader(const uint8_t* hdr, size_t n, int& w, int& h, bool& topDown);
void bmpDecodeRow(const uint8_t* in, int w, Canvas& c, int y);  // file row bytes -> canvas row y

// File naming. `names` are bare file names in a folder.
int nextIndex(const std::vector<std::string>& names, char prefix);  // d12.bmp -> 13
std::string freeName(int index);                                    // "d13.bmp"
std::string todoName(uint32_t taskId);                              // "t7.bmp"
bool isDrawingName(const std::string& n, char prefix);

}  // namespace drawing
