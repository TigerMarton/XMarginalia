#include "DrawingCore.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace drawing {

// ---------- Canvas ----------

void Canvas::init(const int w, const int h) {
  w_ = std::max(w, 0);
  h_ = std::max(h, 0);
  bits_.assign(rowBytes() * static_cast<size_t>(h_), 0);
}

bool Canvas::ink(const int x, const int y) const {
  if (x < 0 || y < 0 || x >= w_ || y >= h_) return false;
  return (bits_[static_cast<size_t>(y) * rowBytes() + static_cast<size_t>(x >> 3)] & (0x80 >> (x & 7))) != 0;
}

void Canvas::set(const int x, const int y, const bool on) {
  if (x < 0 || y < 0 || x >= w_ || y >= h_) return;
  uint8_t& b = bits_[static_cast<size_t>(y) * rowBytes() + static_cast<size_t>(x >> 3)];
  const uint8_t m = static_cast<uint8_t>(0x80 >> (x & 7));
  if (on) {
    b |= m;
  } else {
    b = static_cast<uint8_t>(b & ~m);
  }
}

void Canvas::fillAll(const bool on) { std::fill(bits_.begin(), bits_.end(), on ? 0xFF : 0x00); }

bool Canvas::blank() const {
  const size_t rb = rowBytes();
  for (int y = 0; y < h_; ++y) {
    for (size_t i = 0; i < rb; ++i) {
      uint8_t b = bits_[static_cast<size_t>(y) * rb + i];
      if (i == rb - 1 && (w_ & 7)) b = static_cast<uint8_t>(b & (0xFF << (8 - (w_ & 7))));  // padding bits do not count
      if (b) return false;
    }
  }
  return true;
}

// A dab of width s covers the pixels whose centre lies inside a circle of
// diameter s: 1 = one pixel, 2 = a 2x2 block, 4 and 8 get rounded corners.
void Canvas::stamp(const int cx, const int cy, const int sizeIdx, const bool on) {
  const int s = kSizes[std::clamp(sizeIdx, 0, 3)];
  if (s == 1) return set(cx, cy, on);
  const int lo = -(s / 2 - 1);  // 2 -> 0..1, 4 -> -1..2, 8 -> -3..4
  const int hi = s / 2;
  for (int dy = lo; dy <= hi; ++dy) {
    for (int dx = lo; dx <= hi; ++dx) {
      // Centre of this pixel from the dab centre (cx + 0.5, cy + 0.5), x2.
      const int px = 2 * dx - 1;
      const int py = 2 * dy - 1;
      if (px * px + py * py <= s * s) set(cx + dx, cy + dy, on);
    }
  }
}

void Canvas::line(int x0, int y0, const int x1, const int y1, const int sizeIdx, const bool on) {
  const int dx = std::abs(x1 - x0);
  const int dy = -std::abs(y1 - y0);
  const int sx = x0 < x1 ? 1 : -1;
  const int sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  for (;;) {
    stamp(x0, y0, sizeIdx, on);
    if (x0 == x1 && y0 == y1) break;
    const int e2 = 2 * err;
    if (e2 >= dy) {
      err += dy;
      x0 += sx;
    }
    if (e2 <= dx) {
      err += dx;
      y0 += sy;
    }
  }
}

// ---------- Drawing ----------

void Drawing::init(const int w, const int h) {
  base_.init(w, h);
  cur_.init(w, h);
  strokes_.clear();
  points_ = 0;
  down_ = false;
  modified_ = false;
}

void Drawing::loadBase(const Canvas& c) {
  base_ = c;
  cur_ = c;
  strokes_.clear();
  points_ = 0;
  down_ = false;
  modified_ = false;
}

void Drawing::begin(const int x, const int y, const int sizeIdx, const bool erase) {
  if (down_) end();
  if (strokes_.size() >= kMaxStrokes || points_ >= kMaxPoints) bake();
  Stroke s;
  s.size = static_cast<uint8_t>(std::clamp(sizeIdx, 0, 3));
  s.erase = erase;
  s.pts.push_back({static_cast<int16_t>(x), static_cast<int16_t>(y)});
  cur_.stamp(x, y, s.size, !erase);
  points_ += 1;
  strokes_.push_back(std::move(s));
  down_ = true;
  modified_ = true;
}

void Drawing::extend(const int x, const int y) {
  if (!down_ || strokes_.empty()) return;
  Stroke& s = strokes_.back();
  const Point last = s.pts.back();
  if (last.x == x && last.y == y) return;
  if (points_ >= kMaxPoints) {  // out of room: keep drawing, just not replayable
    cur_.line(last.x, last.y, x, y, s.size, !s.erase);
    s.pts.back() = {static_cast<int16_t>(x), static_cast<int16_t>(y)};
    return;
  }
  cur_.line(last.x, last.y, x, y, s.size, !s.erase);
  s.pts.push_back({static_cast<int16_t>(x), static_cast<int16_t>(y)});
  points_ += 1;
}

void Drawing::end() { down_ = false; }

static void applyStroke(Canvas& cv, const Stroke& s) {
  if (s.wipe) return cv.fillAll(false);
  for (size_t i = 0; i < s.pts.size(); ++i) {
    const Point p = s.pts[i];
    if (i == 0) {
      cv.stamp(p.x, p.y, s.size, !s.erase);
    } else {
      cv.line(s.pts[i - 1].x, s.pts[i - 1].y, p.x, p.y, s.size, !s.erase);
    }
  }
}

void Drawing::replay() {
  cur_ = base_;
  for (const Stroke& s : strokes_) applyStroke(cur_, s);
}

void Drawing::bake() {
  // Fold the oldest strokes into the base until there is room again.
  while (!strokes_.empty() && (strokes_.size() >= kMaxStrokes - 10 || points_ >= kMaxPoints - 2000)) {
    const Stroke& s = strokes_.front();
    applyStroke(base_, s);
    points_ -= s.pts.size();
    strokes_.erase(strokes_.begin());
  }
}

bool Drawing::undo() {
  if (down_) end();
  if (strokes_.empty()) return false;
  points_ -= strokes_.back().pts.size();
  strokes_.pop_back();
  replay();
  modified_ = true;
  return true;
}

// Clear is a stroke too, so Undo brings the page back.
void Drawing::clear() {
  if (down_) end();
  if (strokes_.size() >= kMaxStrokes) bake();
  Stroke s;
  s.wipe = true;
  strokes_.push_back(std::move(s));
  cur_.fillAll(false);
  modified_ = true;
}

// ---------- BMP ----------

size_t bmpRowStride(const int w) {
  const size_t bytes = static_cast<size_t>((w + 3) / 4);  // 2 bits a pixel
  return (bytes + 3) & ~static_cast<size_t>(3);
}

static void put32(uint8_t* p, const uint32_t v) {
  p[0] = static_cast<uint8_t>(v);
  p[1] = static_cast<uint8_t>(v >> 8);
  p[2] = static_cast<uint8_t>(v >> 16);
  p[3] = static_cast<uint8_t>(v >> 24);
}

void bmpHeader(const int w, const int h, uint8_t out[kBmpHeaderBytes]) {
  std::memset(out, 0, kBmpHeaderBytes);
  const uint32_t dataBytes = static_cast<uint32_t>(bmpRowStride(w) * static_cast<size_t>(h));
  out[0] = 'B';
  out[1] = 'M';
  put32(out + 2, kBmpHeaderBytes + dataBytes);
  put32(out + 10, kBmpHeaderBytes);
  put32(out + 14, 40);
  put32(out + 18, static_cast<uint32_t>(w));
  put32(out + 22, static_cast<uint32_t>(h));  // positive: rows run bottom-up
  out[26] = 1;
  out[28] = 2;  // bits per pixel
  put32(out + 34, dataBytes);
  put32(out + 46, 4);  // colours used
  // Palette (B,G,R,0): the four native greys, so the firmware maps them 1:1.
  const uint8_t grey[4] = {0, 85, 170, 255};
  for (int i = 0; i < 4; ++i) {
    uint8_t* e = out + 54 + 4 * i;
    e[0] = e[1] = e[2] = grey[i];
  }
}

void bmpEncodeRow(const Canvas& c, const int y, uint8_t* out) {
  const size_t stride = bmpRowStride(c.width());
  std::memset(out, 0xFF, stride);  // white; padding too
  for (int x = 0; x < c.width(); ++x) {
    if (!c.ink(x, y)) continue;
    out[x >> 2] = static_cast<uint8_t>(out[x >> 2] & ~(0x03 << (6 - 2 * (x & 3))));  // index 0 = black
  }
}

static uint32_t get32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}

bool bmpParseHeader(const uint8_t* hdr, const size_t n, int& w, int& h, bool& topDown) {
  if (n < static_cast<size_t>(kBmpHeaderBytes) || hdr[0] != 'B' || hdr[1] != 'M') return false;
  if (get32(hdr + 14) != 40 || hdr[28] != 2 || get32(hdr + 30) != 0) return false;
  if (get32(hdr + 10) != static_cast<uint32_t>(kBmpHeaderBytes)) return false;
  const int32_t ww = static_cast<int32_t>(get32(hdr + 18));
  const int32_t hh = static_cast<int32_t>(get32(hdr + 22));
  if (ww <= 0 || ww > 2000 || hh == 0 || std::abs(hh) > 2000) return false;
  w = ww;
  topDown = hh < 0;
  h = std::abs(hh);
  return true;
}

void bmpDecodeRow(const uint8_t* in, const int w, Canvas& c, const int y) {
  for (int x = 0; x < w; ++x) {
    const int idx = (in[x >> 2] >> (6 - 2 * (x & 3))) & 3;
    if (idx <= 1) c.set(x, y, true);  // the darker half is ink
  }
}

// ---------- names ----------

bool isDrawingName(const std::string& n, const char prefix) {
  if (n.size() < 6 || n[0] != prefix) return false;
  if (n.compare(n.size() - 4, 4, ".bmp") != 0) return false;
  for (size_t i = 1; i + 4 < n.size(); ++i) {
    if (n[i] < '0' || n[i] > '9') return false;
  }
  return true;
}

int nextIndex(const std::vector<std::string>& names, const char prefix) {
  long best = 0;
  for (const std::string& n : names) {
    if (!isDrawingName(n, prefix)) continue;
    best = std::max(best, std::strtol(n.c_str() + 1, nullptr, 10));
  }
  return static_cast<int>(best) + 1;
}

std::string freeName(const int index) { return "d" + std::to_string(index) + ".bmp"; }
std::string todoName(const uint32_t taskId) { return "t" + std::to_string(taskId) + ".bmp"; }

}  // namespace drawing
