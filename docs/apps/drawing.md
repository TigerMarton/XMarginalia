# Drawing

Pen and eraser on a white page, on the Apps shelf. Touch only.

## What it does

- **Gallery.** Two tabs: *Drawings* (free pictures) and *To-do* (pictures attached to a Daybook to-do). Four
  thumbnails a page, newest first, Prev / Next to page. Tap a thumbnail to edit it; *New* starts a page.
- **Page.** Toolbar under the page. Row one: Pen, Eraser, and the widths 1, 2, 4 and 8 px. Row two: Undo, Clear,
  Done. Undo steps back one stroke (Clear counts as one); a long drawing keeps its last ~150 strokes undoable.
- **Saving.** Nothing is asked. Done and Back both save. A page with no ink on it deletes its file, so Clear then
  Done is how a picture is removed.
- **Edges.** A touch that starts at the left, right or top edge is the system gesture, not ink.

## Daybook

With this app built in, a to-do's form gets a *Draw* row: *Add drawing* / *Edit drawing*. Without it the row is
not there, and Daybook builds and runs the same (it looks for `src/apps_local/drawing/` at compile time). A to-do's
picture is kept in `/drawing/todo/t<id>.bmp` and listed under the gallery's *To-do* tab. A cancelled new to-do takes
its picture with it. Deleting a to-do leaves its picture on the card (so Undo can bring both back); open it from the
*To-do* tab and clear it to remove it.

## Where the data lives

`/drawing/d<N>.bmp` for free pictures, `/drawing/todo/t<id>.bmp` for to-do pictures. Plain 2-bit BMPs, one page of
the screen's width by its height minus the toolbar (480 x 674 on the X4 Pro, about 81 KB each), black on white. Any
viewer opens them; the card's Bitmap reader draws the thumbnails. A write goes to a `.part` file renamed over the real
one, so a power cut leaves the old picture. A file that is not one of ours is never overwritten.

The rules (the canvas, thick lines, strokes and undo, the BMP bytes, file names) are in `DrawingCore`, which has no
renderer or card in it: `host-tests/drawing/run.sh` runs them on a PC. `DrawingEditor` is the page,
`DrawingActivity` the gallery, `DrawingLink.h` the little Daybook needs to know.

## Not verified

Not run on a device by whoever wrote this note: touch sampling while drawing, panel refresh feel, and how thin lines
look in the gallery thumbnails are checked only on the host with a recording renderer.
