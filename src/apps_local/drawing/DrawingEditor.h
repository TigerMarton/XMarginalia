#pragma once

// The drawing screen: a white page with a two-row toolbar under it. Pen and
// eraser, four widths (1, 2, 4, 8 px), Undo, Clear, Done. Back saves too.
//
// It opens one file. Nothing is asked: a picture with ink is written on the way
// out, a picture wiped blank deletes its file. The gallery and Daybook both
// push this screen with a path and look at the card when it returns.

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "../../activities/Activity.h"
#include "DrawingCore.h"

class DrawingEditor final : public Activity {
 public:
  DrawingEditor(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string path)
      : Activity("DrawingEditor", renderer, mappedInput), path_(std::move(path)) {}

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                          const std::string& path);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool skipLoopDelay() override { return penDown_; }

 private:
  enum class Act : uint8_t { Pen, Eraser, Size, Undo, Clear, Done };
  struct Hit {
    int16_t x, y, w, h;
    Act act;
    int8_t value;
  };

  void layout();
  bool load();
  bool save();
  void finishUp();
  void onBar(Act act, int value);
  void paintCanvas() const;
  void paintBar() const;

  std::string path_;
  drawing::Drawing doc_;
  int canvasW_ = 0, canvasH_ = 0;
  int barY_ = 0;
  bool erase_ = false;
  int size_ = 1;  // index into kSizes; 4 px is a sensible first pen
  bool penDown_ = false;
  bool dirtyShown_ = false;  // ink the screen has not caught up with
  uint32_t lastPaintMs_ = 0;
  int quickPaints_ = 0;  // fast refreshes since the last full one
  bool fullNext_ = false;
  bool loaded_ = false;
  std::vector<Hit> hits_;
  std::atomic<bool> hitsReady_{false};
};
