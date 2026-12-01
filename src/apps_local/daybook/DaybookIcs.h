#pragma once

// iCalendar (.ics) in and out, for sharing and backup. Freestanding like
// DaybookCore, with host tests.
//
// What is kept: events (title, place, note, all-day or timed, several days,
// simple repeats) and tasks (title, note, due day, done, list as CATEGORIES,
// simple repeats). What is not: time zones other than UTC and "floating" local
// time, BYDAY / BYMONTHDAY rules, exceptions and edited single occurrences,
// alarms, attendees. Those are skipped or reduced to the plain rule, never fatal.

#include <string>
#include <vector>

#include "DaybookCore.h"

namespace daybook {

// The file in pieces, so a device can write them one at a time without holding
// the whole text: header, one component each, footer.
std::string icsHeader();
std::string icsEvent(const Event& event, Day today);
std::string icsTask(const Task& task, const std::vector<TaskList>& lists, Day today);
std::string icsFooter();

// The whole calendar as one .ics text (CRLF lines, folded at 75 bytes).
// `today` stamps the file.
std::string exportIcs(const std::vector<Event>& events, const std::vector<Task>& tasks,
                      const std::vector<TaskList>& lists, Day today);

struct IcsImport {
  std::vector<Event> events;
  std::vector<Task> tasks;
  std::vector<std::string> categories;  // the list name each task named ("" for none), parallel to tasks
  size_t skipped = 0;                   // components that could not be used
};

// Reads an .ics text. A time ending in Z is moved by `utcOffsetMinutes` into
// local time; other times are taken as local. Ids are left 0 for the caller.
IcsImport parseIcs(const std::string& text, int utcOffsetMinutes, Day today);

}  // namespace daybook
