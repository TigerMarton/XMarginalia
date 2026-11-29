#pragma once

// What Daybook needs to know about Drawing, and nothing else. Daybook includes
// this under __has_include, so deleting src/apps_local/drawing/ removes the
// to-do picture row and the app still builds.

#include <cstdint>
#include <string>

namespace drawing {

constexpr const char* kFreeDir = "/drawing";
constexpr const char* kTodoDir = "/drawing/todo";

inline std::string todoPath(const uint32_t taskId) {
  return std::string(kTodoDir) + "/t" + std::to_string(taskId) + ".bmp";
}

}  // namespace drawing
