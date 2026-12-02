#include "DaybookIcs.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace daybook {

namespace {

// ---------- writing ----------

void putText(std::string& out, const std::string& text) {  // RFC 5545 TEXT escaping
  for (const char c : text) {
    if (c == '\\' || c == ';' || c == ',') {
      out += '\\';
      out += c;
    } else if (c == '\n') {
      out += "\\n";
    } else if (c != '\r') {
      out += c;
    }
  }
}

// One content line, folded at 75 bytes without splitting a UTF-8 letter.
void putLine(std::string& out, const std::string& line) {
  size_t i = 0;
  size_t limit = 75;
  while (line.size() - i > limit) {
    size_t cut = i + limit;
    while (cut > i && (static_cast<unsigned char>(line[cut]) & 0xC0) == 0x80) --cut;
    out.append(line, i, cut - i);
    out += "\r\n ";
    i = cut;
    limit = 74;  // the leading space counts
  }
  out.append(line, i, std::string::npos);
  out += "\r\n";
}

std::string ymd(const Day day) {
  const Date d = civilFromDays(day);
  char buf[16];
  std::snprintf(buf, sizeof buf, "%04d%02d%02d", d.y, d.m, d.d);
  return buf;
}

std::string ymdhms(const Day day, const int minutes) {
  char buf[16];
  std::snprintf(buf, sizeof buf, "T%02d%02d00", minutes / 60, minutes % 60);
  return ymd(day) + buf;
}

void putRule(std::string& out, const Repeat repeat, const int every, const bool hasUntil, const Day until) {
  if (repeat == Repeat::None || repeat == Repeat::Dates) return;  // picked days go out as RDATE
  static constexpr const char* kFreq[] = {"", "DAILY", "WEEKLY", "MONTHLY", "YEARLY"};
  std::string rule = std::string("RRULE:FREQ=") + kFreq[static_cast<int>(repeat)];
  if (every > 1) rule += ";INTERVAL=" + std::to_string(every);
  if (hasUntil) rule += ";UNTIL=" + ymd(until);
  putLine(out, rule);
}

// ---------- reading ----------

struct Prop {
  std::string name;    // upper case, no parameters
  std::string params;  // upper case, what sat between the name and the colon
  std::string value;
};

std::string upper(std::string s) {
  for (char& c : s) {
    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
  }
  return s;
}

std::string unescapeText(const std::string& s) {
  std::string out;
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '\\' && i + 1 < s.size()) {
      const char n = s[++i];
      out += (n == 'n' || n == 'N') ? '\n' : n;
    } else {
      out += s[i];
    }
  }
  return out;
}

std::string clipUtf8(std::string s, const size_t max) {
  if (s.size() <= max) return s;
  size_t cut = max;
  while (cut > 0 && (static_cast<unsigned char>(s[cut]) & 0xC0) == 0x80) --cut;
  s.resize(cut);
  return s;
}

std::string trim(const std::string& s) {
  size_t a = 0;
  size_t b = s.size();
  while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) ++a;
  while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) --b;
  return s.substr(a, b - a);
}

// "20261129" or "20261129T093000" or with a trailing Z.
struct When {
  bool ok = false;
  bool dateOnly = true;
  bool utc = false;
  Day day = 0;
  int minutes = 0;
};

When parseWhen(const std::string& text) {
  When w;
  const std::string s = trim(text);
  if (s.size() < 8) return w;
  for (size_t i = 0; i < 8; ++i) {
    if (s[i] < '0' || s[i] > '9') return w;
  }
  const int y = std::atoi(s.substr(0, 4).c_str());
  const int m = std::atoi(s.substr(4, 2).c_str());
  const int d = std::atoi(s.substr(6, 2).c_str());
  if (y < 1970 || y > 2200 || m < 1 || m > 12 || d < 1 || d > daysInMonth(y, m)) return w;
  w.day = daysFromCivil(y, m, d);
  w.ok = true;
  if (s.size() >= 15 && s[8] == 'T') {
    const int hh = std::atoi(s.substr(9, 2).c_str());
    const int mm = std::atoi(s.substr(11, 2).c_str());
    if (hh >= 0 && hh < 24 && mm >= 0 && mm < 60) {
      w.dateOnly = false;
      w.minutes = hh * 60 + mm;
      w.utc = s.back() == 'Z';
    }
  }
  return w;
}

// Moves a UTC time into local time (day may change).
void toLocal(When& w, const int offsetMinutes) {
  if (!w.utc || w.dateOnly) return;
  int total = w.minutes + offsetMinutes;
  while (total < 0) {
    total += 1440;
    --w.day;
  }
  while (total >= 1440) {
    total -= 1440;
    ++w.day;
  }
  w.minutes = total;
  w.utc = false;
}

struct Rule {
  Repeat repeat = Repeat::None;
  int every = 1;
  bool hasUntil = false;
  Day until = 0;
  int count = 0;  // 0 = no COUNT
};

Rule parseRule(const std::string& value) {
  Rule r;
  size_t pos = 0;
  while (pos <= value.size()) {
    size_t semi = value.find(';', pos);
    if (semi == std::string::npos) semi = value.size();
    const std::string part = upper(value.substr(pos, semi - pos));
    pos = semi + 1;
    const size_t eq = part.find('=');
    if (eq == std::string::npos) continue;
    const std::string key = part.substr(0, eq);
    const std::string val = part.substr(eq + 1);
    if (key == "FREQ") {
      r.repeat = val == "DAILY"     ? Repeat::Daily
                 : val == "WEEKLY"  ? Repeat::Weekly
                 : val == "MONTHLY" ? Repeat::Monthly
                 : val == "YEARLY"  ? Repeat::Yearly
                                    : Repeat::None;
    } else if (key == "INTERVAL") {
      r.every = std::clamp(std::atoi(val.c_str()), 1, 99);
    } else if (key == "UNTIL") {
      const When w = parseWhen(val);
      if (w.ok) {
        r.hasUntil = true;
        r.until = w.day;
      }
    } else if (key == "COUNT") {
      r.count = std::clamp(std::atoi(val.c_str()), 0, 999);
    }
  }
  return r;
}

// COUNT=n becomes an UNTIL: the start of the n-th showing.
Day untilFromCount(const Day start, const Rule& r) {
  Day d = start;
  for (int i = 1; i < r.count; ++i) {
    switch (r.repeat) {
      case Repeat::Daily:
        d += r.every;
        break;
      case Repeat::Weekly:
        d += 7 * r.every;
        break;
      case Repeat::Monthly:
        d = addMonths(d, r.every);
        break;
      case Repeat::Yearly:
        d = addMonths(d, 12 * r.every);
        break;
      case Repeat::Dates:
      case Repeat::None:
        return d;
    }
  }
  return clampDay(d);
}

}  // namespace

std::string icsHeader() {
  std::string out;
  putLine(out, "BEGIN:VCALENDAR");
  putLine(out, "VERSION:2.0");
  putLine(out, "PRODID:-//Daybook//X4//EN");
  putLine(out, "CALSCALE:GREGORIAN");
  return out;
}

std::string icsFooter() {
  std::string out;
  putLine(out, "END:VCALENDAR");
  return out;
}

std::string icsEvent(const Event& ev, const Day today) {
  std::string out;
  putLine(out, "BEGIN:VEVENT");
  putLine(out, "UID:daybook-e" + std::to_string(ev.id) + "@x4");
  putLine(out, "DTSTAMP:" + ymd(today) + "T000000Z");
  std::string s = "SUMMARY:";
  putText(s, ev.title);
  putLine(out, s);
  if (ev.allDay) {
    putLine(out, "DTSTART;VALUE=DATE:" + ymd(ev.start));
    putLine(out, "DTEND;VALUE=DATE:" + ymd(ev.end + 1));  // the end day is exclusive
  } else {
    putLine(out, "DTSTART:" + ymdhms(ev.start, ev.startMin));
    if (ev.endMin > ev.startMin || (ev.end > ev.start && ev.endMin > 0)) {
      putLine(out, "DTEND:" + ymdhms(ev.end, ev.endMin));
    }
  }
  if (!ev.location.empty()) {
    s = "LOCATION:";
    putText(s, ev.location);
    putLine(out, s);
  }
  if (!ev.note.empty()) {
    s = "DESCRIPTION:";
    putText(s, ev.note);
    putLine(out, s);
  }
  putRule(out, ev.repeat, ev.every, ev.hasUntil, ev.until);
  if (ev.repeat == Repeat::Dates && !ev.dates.empty()) {  // the hand-picked days
    std::string days = ev.allDay ? "RDATE;VALUE=DATE:" : "RDATE:";
    for (size_t i = 0; i < ev.dates.size(); ++i) {
      days += (i ? "," : "") + (ev.allDay ? ymd(ev.dates[i]) : ymdhms(ev.dates[i], ev.startMin));
    }
    putLine(out, days);
  }
  if (!ev.from.empty()) {
    s = "X-DAYBOOK-FROM:";
    putText(s, ev.from);
    putLine(out, s);
  }
  putLine(out, "END:VEVENT");
  return out;
}

std::string icsTask(const Task& t, const std::vector<TaskList>& lists, const Day today) {
  std::string out;
  putLine(out, "BEGIN:VTODO");
  putLine(out, "UID:daybook-t" + std::to_string(t.id) + "@x4");
  putLine(out, "DTSTAMP:" + ymd(today) + "T000000Z");
  putLine(out, "CREATED:" + ymd(t.created) + "T000000Z");
  std::string s = "SUMMARY:";
  putText(s, t.title);
  putLine(out, s);
  if (!t.note.empty()) {
    s = "DESCRIPTION:";
    putText(s, t.note);
    putLine(out, s);
  }
  if (t.hasDue) putLine(out, "DUE;VALUE=DATE:" + ymd(t.due));
  if (t.done) {
    putLine(out, "STATUS:COMPLETED");
    putLine(out, "COMPLETED:" + ymdhms(t.doneOn, t.doneMin >= 0 ? t.doneMin : 0));
  } else {
    putLine(out, "STATUS:NEEDS-ACTION");
  }
  for (const TaskList& l : lists) {
    if (l.id == t.list) {
      s = "CATEGORIES:";
      putText(s, l.name);
      putLine(out, s);
      break;
    }
  }
  if (t.hasDue) putRule(out, t.repeat, t.every, false, 0);
  if (t.star) putLine(out, "PRIORITY:1");
  if (!t.from.empty()) {
    s = "X-DAYBOOK-FROM:";
    putText(s, t.from);
    putLine(out, s);
  }
  putLine(out, "END:VTODO");
  return out;
}

std::string exportIcs(const std::vector<Event>& events, const std::vector<Task>& tasks,
                      const std::vector<TaskList>& lists, const Day today) {
  std::string out = icsHeader();
  for (const Event& ev : events) out += icsEvent(ev, today);
  for (const Task& t : tasks) out += icsTask(t, lists, today);
  out += icsFooter();
  return out;
}

IcsImport parseIcs(const std::string& text, const int utcOffsetMinutes, const Day today) {
  IcsImport res;
  // Unfold: a line that starts with a space or tab continues the one before.
  std::vector<std::string> lines;
  size_t pos = 0;
  while (pos < text.size()) {
    size_t eol = text.find('\n', pos);
    if (eol == std::string::npos) eol = text.size();
    std::string line = text.substr(pos, eol - pos);
    pos = eol + 1;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (!line.empty() && (line[0] == ' ' || line[0] == '\t') && !lines.empty()) {
      lines.back() += line.substr(1);
    } else {
      lines.push_back(line);
    }
  }

  enum class In { None, Event, Todo } in = In::None;
  std::vector<Prop> props;
  int depth = 0;  // inside a nested block (an alarm): its lines are not the event's
  const auto finish = [&](const In kind) {
    const auto get = [&](const char* name) -> const Prop* {
      for (const Prop& p : props) {
        if (p.name == name) return &p;
      }
      return nullptr;
    };
    const Prop* summary = get("SUMMARY");
    const std::string title = clipUtf8(summary ? unescapeText(summary->value) : std::string(), kMaxTitle);
    const Prop* desc = get("DESCRIPTION");
    const Prop* rrule = get("RRULE");
    const Rule rule = rrule ? parseRule(rrule->value) : Rule{};
    if (kind == In::Event) {
      const Prop* ds = get("DTSTART");
      When a = ds ? parseWhen(ds->value) : When{};
      if (!a.ok || get("RECURRENCE-ID")) {
        ++res.skipped;
        return;
      }
      toLocal(a, utcOffsetMinutes);
      Event ev;
      ev.title = title.empty() ? std::string("Untitled") : title;
      const Prop* loc = get("LOCATION");
      if (loc) ev.location = clipUtf8(unescapeText(loc->value), kMaxLocation);
      if (desc) ev.note = clipUtf8(unescapeText(desc->value), kMaxNote);
      ev.start = a.day;
      ev.end = a.day;
      ev.allDay = a.dateOnly;
      const Prop* de = get("DTEND");
      When b = de ? parseWhen(de->value) : When{};
      if (a.dateOnly) {
        if (b.ok) ev.end = std::max(a.day, b.day - 1);  // DTEND is exclusive for dates
      } else {
        ev.startMin = static_cast<int16_t>(a.minutes);
        if (b.ok && !b.dateOnly) {
          toLocal(b, utcOffsetMinutes);
          ev.end = std::max(a.day, b.day);
          ev.endMin = static_cast<int16_t>(b.minutes);
          if (ev.end == ev.start && ev.endMin <= ev.startMin) ev.endMin = 0;  // no usable end
        }
      }
      if (const Prop* from = get("X-DAYBOOK-FROM")) ev.from = clipUtf8(trim(unescapeText(from->value)), kMaxFrom);
      if (rule.repeat != Repeat::None) {
        ev.repeat = rule.repeat;
        ev.every = static_cast<uint16_t>(rule.every);
        if (rule.hasUntil) {
          ev.hasUntil = true;
          ev.until = rule.until;
        } else if (rule.count > 0) {
          ev.hasUntil = true;
          ev.until = untilFromCount(ev.start, rule);
        }
      }
      if (ev.repeat == Repeat::None) {  // RDATE lines: the extra days become a hand-picked list
        for (const Prop& p : props) {
          if (p.name != "RDATE") continue;
          size_t at = 0;
          while (at <= p.value.size() && ev.dates.size() < kMaxDates) {
            size_t comma = p.value.find(',', at);
            if (comma == std::string::npos) comma = p.value.size();
            When w = parseWhen(trim(p.value.substr(at, comma - at)));
            at = comma + 1;
            if (!w.ok) continue;
            if (!w.dateOnly) toLocal(w, utcOffsetMinutes);
            if (w.day != ev.start) ev.dates.push_back(w.day);
          }
        }
        if (!ev.dates.empty()) {
          std::sort(ev.dates.begin(), ev.dates.end());
          ev.dates.erase(std::unique(ev.dates.begin(), ev.dates.end()), ev.dates.end());
          ev.repeat = Repeat::Dates;
        }
      }
      res.events.push_back(ev);
      return;
    }
    // A task.
    if (title.empty()) {
      ++res.skipped;
      return;
    }
    Task t;
    t.title = title;
    if (desc) t.note = clipUtf8(unescapeText(desc->value), kMaxTaskNote);
    t.created = today;
    if (const Prop* cr = get("CREATED")) {
      const When w = parseWhen(cr->value);
      if (w.ok) t.created = w.day;
    }
    if (const Prop* du = get("DUE")) {
      When w = parseWhen(du->value);
      if (w.ok) {
        toLocal(w, utcOffsetMinutes);
        t.hasDue = true;
        t.due = w.day;
      }
    }
    const Prop* status = get("STATUS");
    const Prop* completed = get("COMPLETED");
    if ((status && upper(trim(status->value)) == "COMPLETED") || completed) {
      t.done = true;
      t.doneOn = today;
      if (completed) {
        When w = parseWhen(completed->value);
        if (w.ok) {
          toLocal(w, utcOffsetMinutes);
          t.doneOn = w.day;
          if (!w.dateOnly) t.doneMin = w.minutes;
        }
      }
    }
    if (rule.repeat != Repeat::None && t.hasDue) {
      t.repeat = rule.repeat;
      t.every = static_cast<uint16_t>(rule.every);
    }
    if (const Prop* pr = get("PRIORITY")) {
      const int p = std::atoi(pr->value.c_str());
      t.star = p >= 1 && p <= 4;  // iCalendar: 1 is the highest, 1 to 4 count as high
    }
    if (const Prop* from = get("X-DAYBOOK-FROM")) t.from = clipUtf8(trim(unescapeText(from->value)), kMaxFrom);
    const Prop* cat = get("CATEGORIES");
    std::string c = cat ? unescapeText(cat->value) : std::string();
    const size_t comma = cat ? cat->value.find(',') : std::string::npos;  // first category only
    if (comma != std::string::npos) c = unescapeText(cat->value.substr(0, comma));
    res.tasks.push_back(t);
    res.categories.push_back(clipUtf8(trim(c), kMaxListName));
  };

  for (const std::string& line : lines) {
    const size_t colon = line.find(':');
    if (colon == std::string::npos) continue;
    std::string head = upper(line.substr(0, colon));
    const std::string value = line.substr(colon + 1);
    if (head == "BEGIN") {
      const std::string v = upper(trim(value));
      if (in != In::None) {
        ++depth;
      } else if (v == "VEVENT" || v == "VTODO") {
        in = v == "VEVENT" ? In::Event : In::Todo;
        props.clear();
      }
      continue;
    }
    if (head == "END") {
      const std::string v = upper(trim(value));
      if (depth > 0) {
        --depth;
        continue;
      }
      if ((in == In::Event && v == "VEVENT") || (in == In::Todo && v == "VTODO")) {
        finish(in);
        in = In::None;
      }
      continue;
    }
    if (in == In::None || depth > 0) continue;
    Prop p;
    const size_t semi = head.find(';');
    p.name = head.substr(0, semi);
    if (semi != std::string::npos) p.params = head.substr(semi + 1);
    p.value = value;
    // A nested block (an alarm inside an event) must not overwrite the event's own fields.
    props.push_back(std::move(p));
  }
  return res;
}

}  // namespace daybook
