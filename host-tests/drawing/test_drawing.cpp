#include <cstdio>
#include <string>
#include <vector>

#include "../../src/apps_local/drawing/DrawingCore.h"

using namespace drawing;

static int g_fail = 0, g_checks = 0;
#define CHECK(c)                                       \
  do {                                                 \
    ++g_checks;                                        \
    if (!(c)) {                                        \
      ++g_fail;                                        \
      std::printf("FAIL line %d: %s\n", __LINE__, #c); \
    }                                                  \
  } while (0)

static int count(const Canvas& c) {
  int n = 0;
  for (int y = 0; y < c.height(); ++y)
    for (int x = 0; x < c.width(); ++x) n += c.ink(x, y) ? 1 : 0;
  return n;
}

int main() {
  // Dab sizes: pixels covered by one stamp.
  {
    Canvas c;
    c.init(40, 40);
    CHECK(c.blank());
    c.stamp(20, 20, 0, true);
    CHECK(count(c) == 1 && c.ink(20, 20));
    c.fillAll(false);
    c.stamp(20, 20, 1, true);
    CHECK(count(c) == 4);
    c.fillAll(false);
    c.stamp(20, 20, 2, true);
    CHECK(count(c) == 12);  // 4x4 with the corners rounded off
    c.fillAll(false);
    c.stamp(20, 20, 3, true);
    CHECK(count(c) > 40 && count(c) < 64);
    // Symmetric about the dab centre (x 16..23).
    for (int d = 0; d < 4; ++d) CHECK(c.ink(20 - d, 20) == c.ink(19 + d, 20));
    c.stamp(20, 20, 3, false);  // erase with the same dab removes it all
    CHECK(c.blank());
  }
  // Clipping at the edges never crashes or wraps.
  {
    Canvas c;
    c.init(30, 20);
    c.stamp(0, 0, 3, true);
    c.stamp(29, 19, 3, true);
    c.line(-50, -50, 100, 100, 1, true);
    CHECK(!c.ink(-1, 0) && !c.ink(30, 0));
    CHECK(c.ink(10, 10));
    c.init(30, 20);
    CHECK(c.blank());
  }
  // A line is connected and as wide as its pen.
  {
    Canvas c;
    c.init(100, 50);
    c.line(10, 25, 90, 25, 0, true);
    CHECK(count(c) == 81);
    c.fillAll(false);
    c.line(10, 25, 90, 25, 2, true);
    for (int x = 12; x <= 88; ++x) CHECK(c.ink(x, 24) && c.ink(x, 27) && !c.ink(x, 23) && !c.ink(x, 28));
    c.fillAll(false);
    c.line(5, 5, 60, 40, 0, true);  // diagonal: no gaps in x
    for (int x = 5; x <= 60; ++x) {
      bool any = false;
      for (int y = 0; y < 50; ++y) any = any || c.ink(x, y);
      CHECK(any);
    }
  }
  // Strokes, undo, clear.
  {
    Drawing d;
    d.init(80, 60);
    CHECK(!d.canUndo() && !d.modified() && !d.undo());
    d.begin(10, 10, 0, false);
    d.extend(40, 10);
    d.end();
    const int one = count(d.canvas());
    CHECK(one == 31 && d.modified() && d.canUndo());
    d.begin(10, 30, 1, false);
    d.extend(40, 30);
    d.end();
    const int two = count(d.canvas());
    CHECK(two > one);
    // Eraser removes the first stroke's middle.
    d.begin(25, 5, 2, true);
    d.extend(25, 15);
    d.end();
    CHECK(count(d.canvas()) < two);
    CHECK(!d.canvas().ink(25, 10));
    CHECK(d.undo());
    CHECK(count(d.canvas()) == two);
    CHECK(d.undo());
    CHECK(count(d.canvas()) == one);
    CHECK(d.undo());
    CHECK(d.canvas().blank());
    CHECK(!d.canUndo());
    // Clear is undoable.
    d.begin(10, 10, 0, false);
    d.extend(40, 10);
    d.end();
    d.clear();
    CHECK(d.canvas().blank());
    CHECK(d.undo());
    CHECK(count(d.canvas()) == one);
    // Moving without the pen down draws nothing.
    d.end();
    d.extend(70, 50);
    CHECK(count(d.canvas()) == one);
    // Opening a picture: its pixels survive undo of later strokes.
    Canvas base;
    base.init(80, 60);
    base.line(0, 0, 79, 0, 0, true);
    d.loadBase(base);
    CHECK(!d.modified());
    d.begin(5, 30, 0, false);
    d.extend(30, 30);
    d.end();
    CHECK(d.undo());
    CHECK(d.canvas().ink(40, 0) && !d.canvas().ink(10, 30));
    CHECK(!d.undo());
  }
  // A long session folds old strokes into the base instead of growing.
  {
    Drawing d;
    d.init(200, 100);
    for (int i = 0; i < 400; ++i) {
      d.begin(i % 190, 5, 0, false);
      d.extend(i % 190, 90);
      d.end();
    }
    int undone = 0;
    while (d.undo()) ++undone;
    CHECK(undone > 50 && undone <= static_cast<int>(kMaxStrokes));
    CHECK(!d.canvas().blank());  // the folded ones stay drawn
  }
  // BMP round trip, odd width so the padding is exercised.
  {
    Canvas c;
    c.init(37, 11);
    c.line(1, 1, 35, 9, 1, true);
    c.stamp(36, 5, 0, true);
    uint8_t hdr[kBmpHeaderBytes];
    bmpHeader(37, 11, hdr);
    int w = 0, h = 0;
    bool top = true;
    CHECK(bmpParseHeader(hdr, sizeof hdr, w, h, top) && w == 37 && h == 11 && !top);
    CHECK(bmpRowStride(37) == 12 && bmpRowStride(480) == 120 && bmpRowStride(5) == 4);
    Canvas back;
    back.init(37, 11);
    std::vector<uint8_t> row(bmpRowStride(37));
    for (int y = 0; y < 11; ++y) {
      bmpEncodeRow(c, y, row.data());
      bmpDecodeRow(row.data(), 37, back, y);
    }
    CHECK(back.bits() == c.bits());
    // Blank page is all white, header sizes agree with the data.
    Canvas blank;
    blank.init(37, 11);
    bmpEncodeRow(blank, 3, row.data());
    for (uint8_t b : row) CHECK(b == 0xFF);
    CHECK(hdr[10] == kBmpHeaderBytes && hdr[28] == 2);
    const uint32_t size = hdr[2] | (hdr[3] << 8) | (hdr[4] << 16) | (static_cast<uint32_t>(hdr[5]) << 24);
    CHECK(size == kBmpHeaderBytes + 12u * 11u);
    // Not ours: wrong magic, wrong depth, short.
    uint8_t bad[kBmpHeaderBytes];
    for (int i = 0; i < kBmpHeaderBytes; ++i) bad[i] = hdr[i];
    bad[0] = 'X';
    CHECK(!bmpParseHeader(bad, sizeof bad, w, h, top));
    bad[0] = 'B';
    bad[28] = 8;
    CHECK(!bmpParseHeader(bad, sizeof bad, w, h, top));
    CHECK(!bmpParseHeader(hdr, 20, w, h, top));
    // Grey palette entries still count as ink when dark, paper when light.
    uint8_t grey[12] = {0x40, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};  // pixel0 = idx1, 1 = idx0
    Canvas g;
    g.init(8, 1);
    bmpDecodeRow(grey, 8, g, 0);
    CHECK(g.ink(0, 0) && g.ink(1, 0) && g.ink(2, 0));  // idx 1, 0, 0
    grey[0] = 0xB0;                                    // idx 2, 3, 0 ...
    g.init(8, 1);
    bmpDecodeRow(grey, 8, g, 0);
    CHECK(!g.ink(0, 0) && !g.ink(1, 0) && g.ink(2, 0));
  }
  // Names.
  {
    std::vector<std::string> n{"d3.bmp", "d12.bmp", "t99.bmp", "notes.txt", "d.bmp", "dx1.bmp", "d7.bmp.part"};
    CHECK(nextIndex(n, 'd') == 13);
    CHECK(nextIndex(n, 't') == 100);
    CHECK(nextIndex({}, 'd') == 1);
    CHECK(freeName(13) == "d13.bmp" && todoName(7) == "t7.bmp");
    CHECK(isDrawingName("d1.bmp", 'd') && !isDrawingName("t1.bmp", 'd') && !isDrawingName("d.bmp", 'd'));
    CHECK(!isDrawingName("d1.bmp.part", 'd') && !isDrawingName("d1x.bmp", 'd'));
  }

  std::printf("%d checks, %d failed\n", g_checks, g_fail);
  return g_fail ? 1 : 0;
}
