#pragma once

// Drawing: the gallery. Two tabs, "Drawings" (free pictures in /drawing/) and
// "To-do" (pictures attached to a Daybook task, in /drawing/todo/), four
// thumbnails a page. Tap one to edit it, New to start another. The page itself
// is DrawingEditor.
//
// Daybook uses DrawingEditor directly for a task's picture and shows its row
// only when this app is in the build (see DrawingLink.h).

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "../../activities/Activity.h"

class DrawingActivity final : public Activity {
 public:
  DrawingActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Drawing", renderer, mappedInput) {}

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum class Act : uint8_t { Back, TabFree, TabTodo, New, Prev, Next, Open };
  struct Hit {
    int16_t x, y, w, h;
    Act act;
    int16_t value;
  };

  void scan();
  void route(Act act, int value);
  void openEditor(const std::string& path);
  std::string folder() const;

  bool todoTab_ = false;
  int page_ = 0;
  int pages_ = 1;
  std::vector<std::string> names_;  // newest first
  std::vector<Hit> hits_;
  std::atomic<bool> hitsReady_{false};
  bool needScan_ = true;
};
