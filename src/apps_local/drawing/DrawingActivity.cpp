#include "DrawingActivity.h"

#include <Bitmap.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>

#include "../../components/HeaderBackTapTarget.h"
#include "../../components/UITheme.h"
#include "../Shelf.h"
#include "../ui/ToyboxFonts.h"
#include "DrawingCore.h"
#include "DrawingEditor.h"
#include "DrawingLink.h"

namespace dr = drawing;

namespace {

constexpr const char* kTag = "DRAW";
constexpr int kM = 12;
constexpr int kGap = 10;
constexpr int kBarH = 54;
constexpr int kPerPage = 4;

constexpr int kBold = toybox::kReadingBoldFontId;
constexpr int kBoldSmall = toybox::kReadingBoldSmallFontId;
constexpr int kSmall = toybox::kReadingSmallFontId;

}  // namespace

std::unique_ptr<Activity> DrawingActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<DrawingActivity>(renderer, mappedInput);
}

std::string DrawingActivity::folder() const { return todoTab_ ? dr::kTodoDir : dr::kFreeDir; }

void DrawingActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  Storage.ensureDirectoryExists(dr::kFreeDir);
  needScan_ = true;
  hitsReady_ = false;
  requestUpdate();
}

void DrawingActivity::scan() {
  names_.clear();
  const char prefix = todoTab_ ? 't' : 'd';
  for (const auto& entry : Storage.listFiles(folder().c_str(), 500)) {
    std::string n = entry.c_str();
    const size_t s = n.find_last_of('/');
    if (s != std::string::npos) n = n.substr(s + 1);
    if (dr::isDrawingName(n, prefix)) names_.push_back(n);
  }
  auto num = [](const std::string& n) { return std::strtol(n.c_str() + 1, nullptr, 10); };
  std::sort(names_.begin(), names_.end(), [&](const std::string& a, const std::string& b) { return num(a) > num(b); });
  pages_ = std::max(1, (static_cast<int>(names_.size()) + kPerPage - 1) / kPerPage);
  page_ = std::min(page_, pages_ - 1);
  needScan_ = false;
}

void DrawingActivity::openEditor(const std::string& path) {
  auto editor = DrawingEditor::create(renderer, mappedInput, path);
  if (!editor) return;
  startActivityForResult(std::move(editor), [this](const ActivityResult&) {
    needScan_ = true;
    hitsReady_ = false;
  });
}

void DrawingActivity::route(const Act act, const int value) {
  switch (act) {
    case Act::Back:
      shelf::leave(renderer, mappedInput);
      return;
    case Act::TabFree:
    case Act::TabTodo:
      todoTab_ = act == Act::TabTodo;
      page_ = 0;
      needScan_ = true;
      break;
    case Act::New:
      scan();  // a fresh look so two pictures never share a name
      openEditor(folder() + "/" + dr::freeName(dr::nextIndex(names_, 'd')));
      return;
    case Act::Prev:
      page_ = std::max(0, page_ - 1);
      break;
    case Act::Next:
      page_ = std::min(pages_ - 1, page_ + 1);
      break;
    case Act::Open:
      if (value >= 0 && value < static_cast<int>(names_.size()))
        openEditor(folder() + "/" + names_[static_cast<size_t>(value)]);
      return;
  }
  hitsReady_ = false;
  requestUpdate();
}

void DrawingActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    route(Act::Back, 0);
    return;
  }
  if (!hitsReady_.load()) return;
  int x = 0;
  int y = 0;
  if (!mappedInput.wasScreenTapped(x, y)) return;
  if (HeaderBackTapTarget::contains(x, y)) return route(Act::Back, 0);
  for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {
    if (x >= it->x && x < it->x + it->w && y >= it->y && y < it->y + it->h) return route(it->act, it->value);
  }
}

void DrawingActivity::render(RenderLock&&) {
  if (needScan_) scan();
  hits_.clear();
  const int sw = renderer.getScreenWidth();
  const int sh = renderer.getScreenHeight();
  renderer.clearScreen();

  auto box = [&](const int x, const int y, const int w, const int h, const char* label, const bool filled,
                 const Act act, const int v = 0) {
    if (filled) {
      renderer.fillRoundedRect(x, y, w, h, 8, Color::Black);
    } else {
      renderer.drawRoundedRect(x, y, w, h, 2, 8, true);
    }
    const int tw = renderer.getTextWidth(kBoldSmall, label);
    renderer.drawText(kBoldSmall, x + (w - tw) / 2, y + (h - renderer.getLineHeight(kBoldSmall)) / 2, label, !filled);
    hits_.push_back({static_cast<int16_t>(x), static_cast<int16_t>(y), static_cast<int16_t>(w), static_cast<int16_t>(h),
                     act, static_cast<int16_t>(v)});
  };

  // Header: back, title.
  const int top = UITheme::getInstance().getMetrics().topPadding + 6;
  const int hh = renderer.getLineHeight(kBold) + 20;
  box(kM, top, 64, hh, "<", false, Act::Back);
  const char* title = "DRAWING";
  renderer.drawText(kBold, (sw - renderer.getTextWidth(kBold, title)) / 2,
                    top + (hh - renderer.getLineHeight(kBold)) / 2, title, true);
  if (pages_ > 1) {
    const std::string pg = std::to_string(page_ + 1) + "/" + std::to_string(pages_);
    renderer.drawText(kBoldSmall, sw - kM - renderer.getTextWidth(kBoldSmall, pg.c_str()),
                      top + (hh - renderer.getLineHeight(kBoldSmall)) / 2, pg.c_str(), true);
  }
  int y = top + hh + 10;

  // Tabs: free drawings / to-do drawings.
  const int tabW = (sw - 2 * kM - kGap) / 2;
  box(kM, y, tabW, kBarH - 8, "Drawings", !todoTab_, Act::TabFree);
  box(kM + tabW + kGap, y, tabW, kBarH - 8, "To-do", todoTab_, Act::TabTodo);
  y += kBarH - 8 + kGap;

  // Grid, two by two, between the tabs and the bottom bar.
  const int barY = sh - kBarH - kM;
  const int cw = (sw - 2 * kM - kGap) / 2;
  const int ch = (barY - kGap - y - kGap) / 2;
  if (names_.empty()) {
    const char* msg = todoTab_ ? "No to-do drawings" : "No drawings yet";
    renderer.drawText(kBoldSmall, (sw - renderer.getTextWidth(kBoldSmall, msg)) / 2, y + ch / 2, msg, true);
  }
  for (int slot = 0; slot < kPerPage; ++slot) {
    const int idx = page_ * kPerPage + slot;
    if (idx >= static_cast<int>(names_.size())) break;
    const int cx = kM + (slot % 2) * (cw + kGap);
    const int cy = y + (slot / 2) * (ch + kGap);
    renderer.drawRoundedRect(cx, cy, cw, ch, 2, 8, true);
    HalFile f;
    if (Storage.openFileForRead(kTag, folder() + "/" + names_[static_cast<size_t>(idx)], f)) {
      Bitmap bmp(f);
      if (bmp.parseHeaders() == BmpReaderError::Ok) renderer.drawBitmap(bmp, cx + 6, cy + 6, cw - 12, ch - 12);
      f.close();
    }
    hits_.push_back({static_cast<int16_t>(cx), static_cast<int16_t>(cy), static_cast<int16_t>(cw),
                     static_cast<int16_t>(ch), Act::Open, static_cast<int16_t>(idx)});
  }

  // Bottom bar: Prev, New (free tab only) / page, Next.
  const int bw = (sw - 2 * kM - 2 * kGap) / 3;
  box(kM, barY, bw, kBarH, "Prev", false, Act::Prev);
  if (!todoTab_) box(kM + bw + kGap, barY, bw, kBarH, "New", true, Act::New);
  box(kM + 2 * (bw + kGap), barY, bw, kBarH, "Next", false, Act::Next);
  hitsReady_ = true;
  renderer.displayBuffer();
}
