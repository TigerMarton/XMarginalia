#include "DrawingEditor.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>

#include "../ui/ToyboxFonts.h"

namespace dr = drawing;

namespace {

constexpr const char* kTag = "DRAW";
constexpr int kEdge = 24;     // touches that start this close to a side are the Back gesture
constexpr int kTopEdge = 20;  // ... and the top edge opens the control centre
constexpr int kRowH = 54;
constexpr int kGap = 6;
constexpr int kMargin = 8;
constexpr uint32_t kPaintEveryMs = 450;
constexpr int kFullEvery = 10;  // a half refresh after this many fast ones clears the ghosts

constexpr int kFont = toybox::kReadingBoldSmallFontId;

std::string parentDir(const std::string& p) {
  const size_t s = p.find_last_of('/');
  return s == std::string::npos || s == 0 ? std::string("/") : p.substr(0, s);
}

}  // namespace

std::unique_ptr<Activity> DrawingEditor::create(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                                const std::string& path) {
  return makeUniqueNoThrow<DrawingEditor>(renderer, mappedInput, path);
}

void DrawingEditor::layout() {
  const int sw = renderer.getScreenWidth();
  const int sh = renderer.getScreenHeight();
  barY_ = sh - (2 * kRowH + 3 * kGap);
  canvasW_ = sw;
  canvasH_ = barY_;

  // The hit table depends only on the screen, so it is built once, here.
  hits_.clear();
  const int y1 = barY_ + kGap;
  const int y2 = y1 + kRowH + kGap;
  const int inner = sw - 2 * kMargin;
  const int cw = (inner - 5 * kGap) / 6;  // pen, eraser, four widths
  for (int i = 0; i < 6; ++i) {
    const int x = kMargin + i * (cw + kGap);
    if (i == 0)
      hits_.push_back(
          {static_cast<int16_t>(x), static_cast<int16_t>(y1), static_cast<int16_t>(cw), kRowH, Act::Pen, 0});
    else if (i == 1)
      hits_.push_back(
          {static_cast<int16_t>(x), static_cast<int16_t>(y1), static_cast<int16_t>(cw), kRowH, Act::Eraser, 0});
    else
      hits_.push_back({static_cast<int16_t>(x), static_cast<int16_t>(y1), static_cast<int16_t>(cw), kRowH, Act::Size,
                       static_cast<int8_t>(i - 2)});
  }
  const int bw = (inner - 2 * kGap) / 3;
  const Act acts[3] = {Act::Undo, Act::Clear, Act::Done};
  for (int i = 0; i < 3; ++i) {
    hits_.push_back({static_cast<int16_t>(kMargin + i * (bw + kGap)), static_cast<int16_t>(y2),
                     static_cast<int16_t>(bw), kRowH, acts[i], 0});
  }
}

void DrawingEditor::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  layout();
  doc_.init(canvasW_, canvasH_);
  loaded_ = load();
  penDown_ = false;
  hitsReady_ = false;
  fullNext_ = true;
  requestUpdate();
}

void DrawingEditor::onExit() { Activity::onExit(); }

// An existing picture of ours opens for editing; anything else at the path is
// left alone and the page starts blank (and is not saved over it, see save()).
bool DrawingEditor::load() {
  if (!Storage.exists(path_.c_str())) return true;
  HalFile f;
  if (!Storage.openFileForRead(kTag, path_, f)) return false;
  uint8_t hdr[dr::kBmpHeaderBytes];
  int w = 0, h = 0;
  bool topDown = false;
  if (f.read(hdr, sizeof hdr) != static_cast<int>(sizeof hdr) || !dr::bmpParseHeader(hdr, sizeof hdr, w, h, topDown)) {
    f.close();
    LOG_ERR(kTag, "Not a drawing file: %s", path_.c_str());
    return false;
  }
  dr::Canvas c;
  c.init(canvasW_, canvasH_);
  std::vector<uint8_t> row(dr::bmpRowStride(w));
  for (int k = 0; k < h; ++k) {
    if (f.read(row.data(), row.size()) != static_cast<int>(row.size())) break;
    const int y = topDown ? k : h - 1 - k;
    if (y < canvasH_) dr::bmpDecodeRow(row.data(), w, c, y);
  }
  f.close();
  doc_.loadBase(c);
  return true;
}

bool DrawingEditor::save() {
  if (!loaded_) return false;  // never overwrite a file this screen could not read
  if (!doc_.modified()) return true;
  if (doc_.canvas().blank()) {
    Storage.remove(path_.c_str());
    doc_.markSaved();
    return true;
  }
  Storage.ensureDirectoryExists(parentDir(path_).c_str());
  const std::string part = path_ + ".part";
  Storage.remove(part.c_str());
  HalFile f;
  if (!Storage.openFileForWrite(kTag, part, f)) return false;
  const dr::Canvas& c = doc_.canvas();
  uint8_t hdr[dr::kBmpHeaderBytes];
  dr::bmpHeader(c.width(), c.height(), hdr);
  bool ok = f.write(hdr, sizeof hdr) == sizeof hdr;
  std::vector<uint8_t> row(dr::bmpRowStride(c.width()));
  for (int y = c.height() - 1; ok && y >= 0; --y) {  // bottom-up
    dr::bmpEncodeRow(c, y, row.data());
    ok = f.write(row.data(), row.size()) == row.size();
  }
  f.close();
  if (ok) {
    Storage.remove(path_.c_str());
    ok = Storage.rename(part.c_str(), path_.c_str());
  }
  if (!ok) {
    Storage.remove(part.c_str());
    LOG_ERR(kTag, "Could not save %s", path_.c_str());
    return false;
  }
  doc_.markSaved();
  return true;
}

void DrawingEditor::finishUp() {
  RenderLock lock(*this);
  save();
  lock.unlock();
  finish();
}

void DrawingEditor::onBar(const Act act, const int value) {
  RenderLock lock(*this);
  switch (act) {
    case Act::Pen:
      erase_ = false;
      break;
    case Act::Eraser:
      erase_ = true;
      break;
    case Act::Size:
      size_ = std::clamp(value, 0, 3);
      break;
    case Act::Undo:
      doc_.undo();
      fullNext_ = true;
      break;
    case Act::Clear:
      doc_.clear();
      fullNext_ = true;
      break;
    case Act::Done:
      lock.unlock();
      finishUp();
      return;
  }
  lock.unlock();
  requestUpdate();
}

void DrawingEditor::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    finishUp();
    return;
  }
  if (!hitsReady_.load()) return;

  int x = 0;
  int y = 0;
  const bool held = mappedInput.isScreenTouchHeld(x, y);

  if (penDown_) {
    if (held) {
      RenderLock lock(*this);
      doc_.extend(std::clamp(x, 0, canvasW_ - 1), std::clamp(y, 0, canvasH_ - 1));
      dirtyShown_ = true;
      lock.unlock();
      if (millis() - lastPaintMs_ >= kPaintEveryMs) requestUpdate();
      return;
    }
    {
      RenderLock lock(*this);
      doc_.end();
    }
    penDown_ = false;
    if (dirtyShown_) requestUpdate();
    return;
  }

  // A press on the toolbar acts at once; a press on the page starts a stroke.
  int px = 0;
  int py = 0;
  if (mappedInput.wasScreenTouchPressed(px, py)) {
    if (py >= barY_) {
      for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {
        if (px >= it->x && px < it->x + it->w && py >= it->y && py < it->y + it->h) {
          mappedInput.swallowCurrentTouch();
          onBar(it->act, it->value);
          return;
        }
      }
      return;
    }
    const int sw = renderer.getScreenWidth();
    if (px < kEdge || px >= sw - kEdge || py < kTopEdge) return;
    RenderLock lock(*this);
    doc_.begin(px, py, size_, erase_);
    penDown_ = true;
    dirtyShown_ = true;
  }
}

void DrawingEditor::paintCanvas() const {
  const dr::Canvas& c = doc_.canvas();
  const int w = c.width();
  for (int y = 0; y < c.height(); ++y) {
    int x = 0;
    while (x < w) {
      while (x < w && !c.ink(x, y)) ++x;
      if (x >= w) break;
      const int start = x;
      while (x < w && c.ink(x, y)) ++x;
      renderer.fillRect(start, y, x - start, 1, true);
    }
  }
}

void DrawingEditor::paintBar() const {
  const int sw = renderer.getScreenWidth();
  renderer.drawLine(0, barY_ - 1, sw, barY_ - 1);
  // Buttons are cut from the same grid the hits use, so a drawn cell is exactly
  // a tappable one.
  auto cell = [&](const int x, const int y, const int w, const bool on, const char* label, const int dot) {
    if (on) {
      renderer.fillRoundedRect(x, y, w, kRowH, 8, Color::Black);
    } else {
      renderer.drawRoundedRect(x, y, w, kRowH, 2, 8, true);
    }
    if (label) {
      const int tw = renderer.getTextWidth(kFont, label);
      renderer.drawText(kFont, x + (w - tw) / 2, y + (kRowH - renderer.getLineHeight(kFont)) / 2, label, !on);
    }
    if (dot > 0) {  // the pen width itself, at 1:1
      const int cx = x + w / 2;
      const int cy = y + kRowH / 2;
      renderer.fillRect(cx - dot / 2, cy - dot / 2, dot, dot, !on);
    }
  };
  for (const Hit& h : hits_) {
    switch (h.act) {
      case Act::Pen:
        cell(h.x, h.y, h.w, !erase_, "Pen", 0);
        break;
      case Act::Eraser:
        cell(h.x, h.y, h.w, erase_, "Erase", 0);
        break;
      case Act::Size:
        cell(h.x, h.y, h.w, size_ == h.value, nullptr, dr::kSizes[h.value]);
        break;
      case Act::Undo:
        cell(h.x, h.y, h.w, false, "Undo", 0);
        if (!doc_.canUndo()) renderer.fillRectDither(h.x + 2, h.y + 2, h.w - 4, kRowH - 4, Color::LightGray);
        break;
      case Act::Clear:
        cell(h.x, h.y, h.w, false, "Clear", 0);
        break;
      case Act::Done:
        cell(h.x, h.y, h.w, true, "Done", 0);
        break;
    }
  }
}

void DrawingEditor::render(RenderLock&&) {
  renderer.clearScreen();
  paintCanvas();
  paintBar();
  dirtyShown_ = false;
  lastPaintMs_ = millis();
  hitsReady_ = true;

  const bool full = fullNext_ || ++quickPaints_ >= kFullEvery;
  if (full) {
    quickPaints_ = 0;
    fullNext_ = false;
    renderer.displayBuffer(HalDisplay::HALF_REFRESH);
  } else {
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
  }
}
