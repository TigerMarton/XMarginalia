# Daybook

A calendar and task lists in one app, on the Apps shelf. Touch only.

## What it does

- **Home.** A month grid, a week, or an upcoming list (the last choice is kept). Under the month sits the selected day:
  a tap on a day picks it, a second tap (or a tap on the list under the grid) opens it. A tap on the title above the
  grid opens a month picker, and from there a year picker. The bar at the bottom: Today, M / W, List view, then
  Tasks, Find, Settings. Long screens page with Prev / Next and show a scroll bar on the right edge. The side
  buttons page too: a month (or week) on the home grid, a month in the date picker, a page everywhere else.
- **Events.** Name, place, note, all day or from-to times, several days, and repeats (daily, weekly, monthly, yearly,
  every N, until a day). A 31st that lands in a short month moves to the month's end.
- **Tasks.** Up to fourteen lists; each task may have a due day, which also shows on the calendar. Open ones past
  their day are listed first as overdue. A ticked task keeps the day and time it was ticked. A tap on a task opens a
  preview with the whole name, due day, repeat, note and list; Edit opens the form, Done ticks it. A long name takes
  two lines in the list (and is cut with "..." past that); the preview shows all of it. A tap on the list's name on
  a task row goes to that list.
- **Repeating tasks.** A task with a due day can repeat daily, weekly, monthly or yearly, every N. Ticking one leaves
  the ticked copy in the done list and adds a fresh open copy on the next due day after today. (The web page ticks
  without adding the next copy.)
- **Dates.** Every date field (start, end, until, due) opens a month to pick from: `<<` `>>` a year, `<` `>` a month,
  Today, and None / Never where a date may be empty.
- **Calendar files (.ics).** Settings > *Export calendar to the card (.ics)* writes `/daybook/daybook.ics` on the card: all events and
  tasks, readable by phone and PC calendars. *Import calendar from the card (.ics)* reads `/daybook/import.ics` and adds what is not
  here yet (same name and day is skipped, so importing twice changes nothing). A task's CATEGORIES line picks the list
  when it matches a list name. Limits: times in a file with a trailing Z use the device's current UTC offset; only
  simple repeats (RRULE with FREQ, INTERVAL, UNTIL) are kept; single changes to one repeat are skipped.
- **Send and receive.** *Receive from nearby* is the first row in Settings. *Send* on an event or task preview sends
  that one item; Settings > *Send everything nearby* sends the lot. On the other device (also running Daybook),
  Settings > *Receive from nearby*. It uses the firmware's nearby file transfer (the same one as for books, device to device, no WiFi
  network), so the receiver is asked to accept the file. What arrives is added like an import: anything already
  there is skipped. The calendar travels as `daybook-share.txt` in the card's top folder (the transfer only
  carries some file types); Daybook deletes it after use. When exactly one event or task arrives it opens in
  the usual preview (Back returns to Settings); more than one gives a count.
- **Star.** A task's edit form has a *Star* row. Starred open tasks sort first (in the list, the day and Overdue), show
  `*` in front of the name, and the sleep-screen agenda shows the `*` too. In .ics it is `PRIORITY:1`; priorities 1 to 4
  import as a star.
- **Copy.** *Copy* on an event or task preview asks for a day, makes a copy there (an event keeps its length, repeats
  and picked dates move with it; a task is reopened) and opens the copy. The sender's name tag is not copied.
- **Pick dates.** An event's *Repeat* can be *Pick dates*: the start day plus up to 24 other days chosen on a month
  grid (chosen days are inverted; tap again to remove; *Done* goes back, *Clear* removes all). In .ics it is `RDATE`.
  The web page keeps the picked days but they are chosen on the device.
- **Back up.** Settings > *Back up now* writes the whole calendar to `/daybook/backup.ics` (replacing the last one);
  *Restore from backup* adds back what is missing (same name and day is left alone, so edits are not undone and
  deleted items return).
- **Name tag.** Settings > *Your name tag* sets a short name (up to 7 characters). It is sent with what you share, and
  what arrives carries it: a `#name` tag in the top right corner of the row and a "Shared by #name" line in the
  detail. Something that arrives with no tag shows `#other`.
- **Lock.** Settings > *Lock with a 2-digit number* scrambles events, tasks and lists on the card; opening the app then
  shows a 5x5 grid of two-digit numbers (reshuffled every time) and the right number gets in; a wrong tap reshuffles.
  Tap Lock twice to turn it off. The sleep-screen agenda keeps working. This is a curtain, not a safe: two digits are
  a hundred possibilities and the number is found by trying them all (that is how the agenda opens the files without
  asking), so it only stops a casual look at the card. The web page asks for the number first, then reads and writes the locked files; the .ics
  export is written in plain text.
- **Agenda.** Shared items show ` #name` after the title on the sleep-screen agenda.
- **Long names.** A title too long for its row is set smaller and wrapped onto a second line, then cut with "...";
  the same goes for any text box.
- **Find.** Words typed anywhere in an event's name, place or note, or in a task. Case and accents do not matter.
- **Undo.** After a delete, a bar at the bottom brings the event, task or list back. It goes away at the next
  screen change, or when something else is saved.

Limits: 400 events, 500 tasks, 14 lists; dates 1970 to 2200 (the picker will not go past them).

## Where the data lives

`/.crosspoint/daybook/` on the card: `events.txt`, `tasks.txt`, `lists.txt`, `settings.txt`. Plain text, one record
per line, tab separated, first line `V1`. A shared item has its sender's tag as one more last column (event: 13th, task: 11th). With the lock on, events, tasks and lists are hex text starting `DBX1`, and `lock.txt` holds a check text. A ticked task has its tick time as an extra last column, a repeating one two more (repeat, every); files from before
those columns still load. Every write goes to a `.tmp` file that is then renamed over the real one, so a
power cut leaves the old file, never half of a new one. Bad lines are skipped, never fatal.

All the rules (dates, repeats, search, file formats, the sleep-screen layout) are in `DaybookCore`, which has no
Arduino, renderer or card in it, so `host-tests/daybook/run.sh` runs them on a PC. The two Activity files are the
screens and the card.

## Agenda on the sleep screen

Daybook > Settings > *Agenda on the sleep screen* draws a small panel over the Custom sleep screen: today's events that
are not over yet, today's open tasks, a count of overdue ones, and optionally tomorrow. Size is Small (counts only),
Normal or Large; the panel sits at the top or the bottom. On a day with nothing to say there is no panel at all. It is drawn from the files at the moment the device sleeps,
and carries an "as of 21:40" stamp because the screen does not change while the device is asleep. After 21:00 tomorrow
gets the room, because that is what you look at before bed.

This needs the one hook in `SleepActivity.cpp` (`daybook::agendaEnabled()` and `daybook::drawAgenda()`).

## Web page

Settings > *Web page for phone or PC (plugin)* writes a CrossPoint web UI plugin to the card
(`/.crosspoint/plugins/daybook/`: `manifest.json`, `README.md`, `plugin.js`; an existing copy in `/plugins` or
`/.plugins` is updated in place). Turn on Settings > Connectivity > Plugins, open File Transfer, and Daybook is on the
Plugins page. It reads and writes the same four files, so the page and the device agree. The script is one string in
`DaybookPlugin.cpp`, about 32 KB of flash.
Every event and task row has a delete button (also in the edit dialog). Delete asks nothing: a bar with Undo stays for
eight seconds and puts the item back where it was. With the lock on, the page asks for the 2-digit number first.
Items shared from another device show `#name` in the row.

## Tested

Tested by hand on an Xteink X4 Pro (Nov 2026): month, week, list and day views; the month and year picker; adding,
editing, deleting and undoing events and tasks; repeats; lists (up to 14); Find; Settings and every toggle; data
kept across reboots and edited on a PC; the web plugin (install, update, add and tick from the page); the agenda
on the sleep screen (sizes, top or bottom, tomorrow, empty day); Back gestures; page swipes. Core rules also run
on a PC in `host-tests/daybook/run.sh`.
