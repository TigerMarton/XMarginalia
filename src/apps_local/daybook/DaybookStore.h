#pragma once

// Reading and writing Daybook's files on the card, with the light lock (see
// DaybookLock.h) applied to the calendar data when it is on. Shared by the app
// and the sleep-screen agenda, so both see the same files the same way.

#include <cstddef>
#include <cstdint>
#include <string>

namespace daybook {
namespace store {

// A write lands beside itself and is renamed, so a power cut leaves the old file,
// never half of a new one. `scramble` marks the calendar data files (events, tasks,
// lists): they are sealed on write and opened on read when the lock is on.
bool read(const char* path, size_t maxBytes, std::string& out, bool scramble = false);
bool write(const char* path, const std::string& text, bool scramble = false);

// Is the lock on? Looks at the lock file once and remembers; refresh() looks again.
bool locked();
int key();  // the number, or lock::kNoKey; found by trying all hundred, never stored
void refresh();

// Turning it on or off only changes the lock file; the caller then saves the data
// files again so they match.
bool lockOn(int key);
bool lockOff();

uint32_t randomNumber();  // for nonces and the grid; not secret

}  // namespace store
}  // namespace daybook
